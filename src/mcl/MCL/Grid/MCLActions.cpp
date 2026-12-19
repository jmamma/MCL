//* Copyright 2018, Justin Mammarella jmamma@gmail.com */
#include "Grid/MCLActions.h"
#include "Project.h"
#include "MCLGUI.h"
#include "../Drivers/MD/MD.h"
#include "GUI/Pages/Grid/GridPages.h"
#include "Devices/DeviceManager.h"
#include "../Drivers/MidiDevice.h"
#include "Sequencer/MCLSeq.h"
#include "Elektron.h"
#include "EmptyTrack.h"
#if !defined(__AVR__)
#include "Arrangement/MCLArrangement.h"
#include "Host/SpsHostArrBridge.h"
#endif
#include "MDTrack.h"
#include "Grid/GridTask.h"
#include "TrackLoadFadeTarget.h"
#include "../Drivers/Generic/Sequencer/TrackLoadFadeRunner.h"
#include "platform.h"

#define MD_KIT_LENGTH 0x4D0

#if MCL_FEATURE_HOST_ARRANGER_RECORD_HOOKS
static uint32_t mcl_actions_current_q12() {
  uint32_t ticks_per_16th = MidiClock.div192th_ticks_per_16th();
  if (ticks_per_16th == 0) {
    ticks_per_16th = 12;
  }
  const uint32_t div192 = MidiClock.div192th_counter;
  return (div192 / ticks_per_16th) * 12u +
         ((div192 % ticks_per_16th) * 12u) / ticks_per_16th;
}
#endif

#if MCL_FEATURE_HOST_LOAD_FADE_SEEK
uint16_t MCLActions::clear_runtime_fade_elapsed(DeviceTrack *track) {
  if (track == nullptr) {
    return 0;
  }
  TrackLoadFadeData *fade = track->load_fade_data();
  if (fade == nullptr) {
    return 0;
  }
  uint16_t elapsed = fade->elapsed_q12();
  fade->set_elapsed_q12(0);
  return elapsed;
}

void MCLActions::restore_runtime_fade_elapsed(DeviceTrack *track,
                                              uint16_t elapsed) {
  if (elapsed == 0 || track == nullptr) {
    return;
  }
  TrackLoadFadeData *fade = track->load_fade_data();
  if (fade == nullptr) {
    return;
  }
  fade->set_elapsed_q12(elapsed);
}
#else
uint16_t MCLActions::clear_runtime_fade_elapsed(DeviceTrack *) { return 0; }
void MCLActions::restore_runtime_fade_elapsed(DeviceTrack *, uint16_t) {}
#endif

const char *MCLActions::shared_row_name(ElektronDevice **devs,
                                        uint8_t save_dev_mask) {
  // Preserve the existing single-source row naming model: primary device wins.
  if ((save_dev_mask & (1 << 0)) && devs[0] != nullptr) {
    const char *name = devs[0]->getGridRowName();
    if (name != nullptr && name[0] != '\0') {
      return name;
    }
  }

  if ((save_dev_mask & (1 << 1)) && devs[1] != nullptr) {
    const char *name = devs[1]->getGridRowName();
    if (name != nullptr && name[0] != '\0') return name;
  }
  return nullptr;
}

void MCLActions::copy_row_name_text(GridRowHeader &row_header,
                                    const char *name) {
  if (name == nullptr) {
    row_header.name[0] = '\0';
    return;
  }
  strncpy(row_header.name, name, sizeof(row_header.name));
  row_header.name[sizeof(row_header.name) - 1] = '\0';
}

void MCLActions::copy_row_name(GridRowHeader &row_header, const char *name) {
  copy_row_name_text(row_header, name);
  row_header.active = true;
}

void MCLActions::inherit_grid_x_row_name(GridRowHeader *row_headers) {
  for (uint8_t n = 1; n < NUM_GRIDS; n++) {
    copy_row_name_text(row_headers[n], row_headers[0].name);
  }
}

static bool md_import_can_capture_slot(const GridDeviceTrack &gdt) {
  if (gdt.group_type != GROUP_DEV) {
    return false;
  }

  switch (gdt.track_type) {
  case MD_TRACK_TYPE:
  case MDSPSX_TRACK_TYPE:
  case MDFX_TRACK_TYPE:
    return true;
  default:
    return false;
  }
}

bool MCLActions::is_grid_chain_load_mode(uint8_t mode) {
  return mode == LOAD_QUEUE || mode == LOAD_AUTO;
}

uint8_t MCLActions::device_mask_bit(uint8_t device_idx) {
  return device_idx == 0 ? 1 : 2;
}

inline bool MCLActions::row_is_loadable(GridRow row) {
#if defined(__AVR__)
  (void)row;
  return true;
#elif MCL_FEATURE_HOST_ARRANGER && MCL_FEATURE_GRID_PRIVATE_LOADS
  return row < GRID_LENGTH || row == LOAD_QUEUE_PRIVATE_ROW;
#else
  return row < GRID_LENGTH;
#endif
}

inline bool MCLActions::row_uses_private_runtime_source(GridRow row) {
#if MCL_FEATURE_GRID_PRIVATE_LOADS
  return row == LOAD_QUEUE_PRIVATE_ROW;
#else
  (void)row;
  return false;
#endif
}

inline void MCLActions::apply_host_runtime_clip(GridSlot dst,
                                                DeviceTrack *track) {
#if !defined(__AVR__)
  mcl_arrangement.applyClipRuntime(dst, track);
#else
  (void)dst;
  (void)track;
#endif
}

inline void MCLActions::clear_host_runtime_private_source(GridSlot dst) {
#if !defined(__AVR__)
  mcl_arrangement.clearRuntimePrivateSource(dst);
#else
  (void)dst;
#endif
}

inline void MCLActions::clear_host_runtime_private_source_for_row(
    GridSlot dst, GridRow row) {
  if (!row_uses_private_runtime_source(row)) {
    clear_host_runtime_private_source(dst);
  }
}

inline void MCLActions::apply_host_runtime_clip_for_row(GridSlot dst,
                                                        GridRow row,
                                                        DeviceTrack *track) {
  apply_host_runtime_clip(dst, track);
  clear_host_runtime_private_source_for_row(dst, row);
}

#if MCL_FEATURE_HOST_ARRANGER
uint32_t selected_destination_mask(const uint8_t *slot_select_array,
                                   GridSlot load_offset) {
  if (slot_select_array == nullptr) {
    return 0;
  }

  GridSlot first_slot = 255;
  if (load_offset < NUM_SLOTS) {
    for (uint8_t n = 0; n < NUM_SLOTS; ++n) {
      if (slot_select_array[n] != 0) {
        first_slot = n;
        break;
      }
    }
  }

  uint32_t mask = 0;
  for (uint8_t n = 0; n < NUM_SLOTS; ++n) {
    if (slot_select_array[n] == 0) {
      continue;
    }

    GridSlot dst = n;
    if (load_offset < NUM_SLOTS) {
      if (first_slot == 255) {
        continue;
      }
      int mapped = (int)n - (int)first_slot + (int)load_offset;
      if (mapped < 0 || mapped >= NUM_SLOTS) {
        continue;
      }
      dst = (GridSlot)mapped;
    }
    if (dst < NUM_SLOTS) {
      mask |= (uint32_t)(1ul << dst);
    }
  }
  return mask;
}
#endif

DeviceTrack *MCLActions::load_and_prepare_track(GridSlot track_idx, GridRow row,
                                                uint8_t track_type, SeqTrack *seq_track,
                                                uint8_t seq_track_idx, bool &was_rebuilt,
                                                EmptyTrack &scratch,
                                                int8_t link_slot,
                                                GridSlot runtime_dst) {
  DeviceTrack *loaded_track = nullptr;
#if !defined(__AVR__)
  if (!mcl_arrangement.loadQueuedPrivateSource(track_idx, row, scratch,
                                               &loaded_track, runtime_dst)) {
    loaded_track = scratch.load_from_grid_512(track_idx, row);
  }
#else
  loaded_track = scratch.load_from_grid_512(track_idx, row);
#endif
  if (loaded_track == nullptr) {
    return nullptr;
  }
  if (link_slot >= 0) {
    scratch.link.store_in_mem(link_slot, &(links[0]));
  }

  auto *device_track =
      loaded_track->materialize_as(track_type, seq_track_idx, seq_track);
  if (device_track == nullptr) {
    scratch.clear();
    if (loaded_track->active != EMPTY_TRACK_TYPE) {
      scratch.init();
    }
    device_track = scratch.init_track_type(track_type);
    if (seq_track != nullptr) {
      device_track->init(seq_track_idx, seq_track);
    }
    was_rebuilt = true;
    return device_track;
  }

  was_rebuilt = false;
  return device_track;
}

// No STL, no closure, no std::function, cannot make this generic...
// void __attribute__ ((noinline)) FOREACH_GRID_TRACK(void(*fn)(uint8_t,
// uint8_t, uint8_t, MidiDevice*, ElektronDevice*)) { uint8_t grid; uint8_t
// track_idx; MidiDevice *devs[2] = {
// device_manager.primary_device(),
// device_manager.secondary_device(),
//};
// ElektronDevice *elektron_devs[2] = {
// devs[0]->asElektronDevice(),
// devs[1]->asElektronDevice(),
//};
// for (uint8_t i = 0; i < NUM_SLOTS; ++i) {
// if (i < GRID_WIDTH) {
// grid = 0;
// track_idx = i;
//} else {
// grid = 1;
// track_idx = i - GRID_WIDTH;
//}
// fn(i, grid, track_idx, devs[grid], elektron_devs[grid]);
//}
//}

void MCLActions::setup() {
  // DEBUG_PRINTLN(F("mcl actions setup"));
  clear_load_fades();
  init_chains();
  mcl_actions_callbacks.setup_callbacks();
  mcl_actions_midievents.setup_callbacks();
}

void MCLActions::init_chains() {
  for (uint8_t n = 0; n < NUM_SLOTS; n++) {
    chains[n].init();
  }
  clear_deferred_loads();
}

// The point a Manual or Auto load made now goes in at: the next QUANT
// boundary, as manual_transition() takes it.
static uint16_t quant_load_point(uint8_t q) {
  LOCK();
  const uint16_t now = MidiClock.div16th_counter;
  CLEAR_LOCK();
  return (now / q) * q + q;
}

bool MCLActions::chain_hops_before(GridSlot n, uint16_t point) {
  return is_grid_chain_load_mode(chains[n].mode) && links[n].loops != 0 &&
         grid_page.active_slots[n] != SLOT_DISABLED &&
         !(transition_offsets[n] & NO_TRANSITION) &&
         MidiClock.clock_less_than(next_transitions[n], point);
}

void MCLActions::set_pending_load(GridSlot dst, GridRow row, uint16_t at) {
  transition_level[dst] = 0;
  next_transitions[dst] = at;
  transition_offsets[dst] = 0;
  links[dst].row = row;
  links[dst].loops = 1;
}

bool MCLActions::take_deferred_load(GridSlot n) {
  // The chain's own next hop (the handler's recalculation keeps it).
  calc_next_slot_transition(n, false);
  const uint8_t q = get_quant();
  const uint16_t point =
      q == QUANT_LEN ? next_transitions[n] : quant_load_point(q);
  if (chain_hops_before(n, point)) {
    return false;
  }
  const GridRow row = deferred_rows[n];
  deferred_rows[n] = 255;
#if MCL_GRID_IO_PANEL
  load_fade_dir[n] = pick_fade_dir(n, row, deferred_mode);
#endif
  set_pending_load(n, row, point);
  chains[n].init();
  chains[n].mode = deferred_mode;
  grid_page.set_slot_pending(n, SLOT_PENDING);
#if MCL_GRID_IO_PANEL
  hold_outin(n);
#endif
  return true;
}

#if MCL_GRID_IO_PANEL
// Reloading what plays fades it out; a new slot fades the old one out,
// switches and fades in; a silent column fades back in. A forced direction
// is its own code (LOAD_FADE_FORCE_IN / _OUT).
uint8_t MCLActions::pick_fade_dir(GridSlot dst, GridRow row,
                                  uint8_t load_mode) {
  if (!(mcl_cfg.load_fade & 1) ||
      (load_mode != LOAD_MANUAL && load_mode != LOAD_AUTO)) {
    return LOAD_FADE_DIR_NONE;
  }
  const uint8_t dir = mcl_cfg.load_fade >> 1;
  if (dir != 0) {
    return dir;
  }
  const GridRow playing = grid_page.active_slots[dst];
  return playing == SLOT_DISABLED || TrackLoadFadeRunner::silenced(dst)
             ? LOAD_FADE_DIR_IN
             : playing == row ? LOAD_FADE_DIR_OUT : LOAD_FADE_DIR_OUTIN;
}

// Each MD slot fades out from its load point and switches when that ends,
// then fades in. A slot a later non-OUTIN load takes over is let go.
bool MCLActions::hold_outin(GridSlot dst) {
  TrackLoadFadeData fade_out;
  if (load_fade_dir[dst] == LOAD_FADE_DIR_OUTIN &&
      panel_fade(dst, get_grid_dev_track(dst), &fade_out)) {
    fade_out.flags |= TRACK_LOAD_FADE_FLAG_OUT | TRACK_LOAD_FADE_FLAG_THEN_IN;
    const uint16_t at = next_transitions[dst];
    if (start_load_fade_at(
            dst, &fade_out,
            MidiClock.div16th_to_div192(at, transition_offsets[dst])
#if MCL_FEATURE_HOST_LOAD_FADE_SEEK
                ,
            false
#endif
            ,
            false)) {
      next_transitions[dst] = at + fade_out.duration_q12 / 12;
      return true;
    }
  }
  TrackLoadFadeRunner::release(dst);
  return false;
}
#endif

void MCLActions::clear_load_fades(bool preserve_armed_prestart) {
  TrackLoadFadeRunner::clear(preserve_armed_prestart);
}

#if !defined(__AVR__)
void MCLActions::clear_tracks(uint8_t *slot_select_array) {
  if (slot_select_array == nullptr) {
    return;
  }

  bool any = false;
  for (uint8_t n = 0; n < NUM_SLOTS; n++) {
    if (slot_select_array[n] == 0) {
      continue;
    }

    GridDeviceTrack *gdt = get_grid_dev_track(n);
    if (gdt == nullptr || gdt->seq_track == nullptr) {
      continue;
    }

    EmptyTrack scratch;
    auto *ptrack = ((DeviceTrack *)&scratch)->init_track_type(gdt->track_type);
    uint8_t length = gdt->seq_track->length ? gdt->seq_track->length : 16;
    uint8_t speed = gdt->seq_track->speed;
    ptrack->init_defaults();
    ptrack->link.init(255, 0, length, speed);
    ptrack->restore_sound_from_mem_if_type(gdt->mem_slot_idx,
                                           gdt->track_type);
    apply_host_runtime_clip(n, ptrack);
    clear_host_runtime_private_source(n);
    ptrack->load_immediate_cleared(n & 0xF, gdt->seq_track);
    uint16_t fade_elapsed = clear_runtime_fade_elapsed(ptrack);
    ptrack->store_in_mem(gdt->mem_slot_idx);
    restore_runtime_fade_elapsed(ptrack, fade_elapsed);
    start_load_fade_at(n, ptrack->load_fade_data(), MidiClock.div192th_counter);

    grid_page.active_slots[n] = SLOT_DISABLED;
    links[n].init(255, 0, length, speed);
    next_transitions[n] = (uint16_t)-1;
    transition_offsets[n] = 0;
    transition_level[n] = 0;
    send_machine[n] = 0;
    chains[n].init();
    any = true;
  }

  if (any) {
    calc_next_transition();
  }
}
#endif

#if MCL_GRID_IO_PANEL
bool MCLActions::panel_fade(GridSlot slot, GridDeviceTrack *gdt,
                            TrackLoadFadeData *fade) {
  // Used once, so the AUTO chain steps that follow do not fade. The length
  // is FADE's, else QUANT, else (QUANT "-") the slot's own length.
  const uint8_t dir = load_fade_dir[slot];
  if (dir == LOAD_FADE_DIR_NONE || gdt == nullptr) {
    return false;
  }
  load_fade_dir[slot] = LOAD_FADE_DIR_NONE;
  fade->init();
  fade->flags = TRACK_LOAD_FADE_FLAG_ENABLED;
  if (dir == LOAD_FADE_DIR_OUT) {
    fade->flags |= TRACK_LOAD_FADE_FLAG_OUT;
  }
  uint8_t len = mcl_cfg.load_fade_len;
  uint8_t quant = mcl_cfg.chain_load_quant;
  if (len != 0) {
    fade->duration_q12 = 12 * load_fade_steps(len);
  } else if (quant != 1) {
    fade->duration_q12 = (uint16_t)quant * 12;
  } else {
    fade->duration_q12 = (uint16_t)gdt->seq_track->length *
                         gdt->seq_track->get_speed_multiplier_int();
  }
  return true;
}
#endif

bool MCLActions::start_load_fade_at(GridSlot slot,
                                    const TrackLoadFadeData *fade,
                                    uint32_t start_clock
#if MCL_FEATURE_HOST_LOAD_FADE_SEEK
                                    ,
                                    bool allow_prestart
#endif
                                    ,
                                    bool panel) {
  if (slot >= NUM_SLOTS) {
    return false;
  }

  GridDeviceTrack *gdt = get_grid_dev_track(slot);
#if MCL_GRID_IO_PANEL
  TrackLoadFadeData panel_data;
  if (panel && panel_fade(slot, gdt, &panel_data)) {
    fade = &panel_data;
  }
#else
  (void)panel;
#endif
  TrackLoadFadeTarget target;
  const bool ok = resolve_track_load_fade_target(slot, gdt, fade, &target);
  // The runner always clears the slot on entry, so an unresolved target still
  // wipes any prior fade for this slot — matches the pre-refactor behavior.
#if MCL_FEATURE_HOST_LOAD_FADE_SEEK
  TrackLoadFadeRunner::start(slot, target, ok ? fade : nullptr, start_clock,
                             allow_prestart, mcl_seq.primary_output,
                             mcl_seq.secondary_output);
#else
  TrackLoadFadeRunner::start(slot, target, ok ? fade : nullptr, start_clock,
                             mcl_seq.primary_output, mcl_seq.secondary_output);
#endif
  return ok;
}

void MCLActions::kit_reload(uint8_t pattern) {
  // DEBUG_PRINT_FN();
  /*
    if (mcl_actions.do_kit_reload != 255) {
      if (mcl_actions.writepattern == pattern) {
        auto primary =
            device_manager.primary_device()->asElektronDevice();
        auto secondary =
            device_manager.secondary_device()->asElektronDevice();
        if (primary != nullptr) {
          primary->loadKit(mcl_actions.do_kit_reload);
        }
        if (secondary != nullptr) {
          secondary->loadKit(mcl_actions.do_kit_reload);
        }
      }
      mcl_actions.do_kit_reload = 255;
    }
  */
}


GridDeviceTrack *MCLActions::get_grid_dev_track(GridSlot slot_number) {
  if (slot_number >= GRID_WIDTH * 2) { return nullptr; }
  GridIndex grid_idx = 0;
  if (slot_number >= GRID_WIDTH) { slot_number -= GRID_WIDTH; grid_idx = 1; }

  // Find first device that is hosting this slot_number.

  GridDeviceTrack *gdt = &proj.grids[grid_idx].tracks[slot_number];
  if (!gdt->isActive()) { return nullptr; }
  return gdt;
}

void md_import() {

  if (!mcl_gui.wait_for_confirm("Import:", "Overwrite rows?")) {
    return;
  }

  uint8_t track_select_array[NUM_SLOTS] = {0};

  MidiDevice *devs[2];
  device_manager.get_devices(devs);

  for (uint8_t n = 0; n < NUM_SLOTS; n++) {
    GridDeviceTrack *gdt =
        mcl_actions.get_grid_dev_track(n);

    if (gdt == nullptr)
      continue;

    if (gdt->device_idx >= NUM_DEVS)
      continue;

    if (!md_import_can_capture_slot(*gdt))
      continue;

    if (devs[gdt->device_idx] != nullptr &&
        devs[gdt->device_idx]->supports_capability(
            MidiDeviceCapability::MdPatternImport)) {
      track_select_array[n] = 1;
    }
  }

  for (uint8_t n = opt_import_src;
       n < opt_import_src + opt_import_count && n < 128; n++) {
    uint8_t count = n - opt_import_src;
    mcl_gui.draw_progress("IMPORTING", count, opt_import_count);
    mcl_actions.save_tracks(opt_import_dest + count, track_select_array,
                            SAVE_MD_PATTERN_IMPORT, n);
  }

  grid_page.row_scan = GRID_LENGTH;
  grid_page.reload_slot_models = false;
  mcl.setPage(GRID_PAGE);
}

bool MCLActions::save_tracks(GridRow row, uint8_t *slot_select_array,
                             uint8_t merge, uint8_t readpattern) {
  // DEBUG_PRINT_FN();

  EmptyTrack empty_track;

  if (readpattern == 255) {
    readpattern = MD.currentPattern;
  }

  uint8_t save_dev_mask = 0;
  uint8_t saved_grid_mask = 0;
  bool ok = true;
  MidiDevice *devs[NUM_DEVS];
  device_manager.get_devices(devs);
  ElektronDevice *elektron_devs[NUM_DEVS] = {
      devs[0]->asElektronDevice(),
      devs[1]->asElektronDevice(),
  };

  uint8_t i = 0;


  for (i = 0; i < NUM_SLOTS; i++) {
    if (slot_select_array[i] > 0) {
      GridDeviceTrack *gdt = get_grid_dev_track(i);
      if (gdt != nullptr && gdt->device_idx < NUM_DEVS) {
        save_dev_mask |= device_mask_bit(gdt->device_idx);
      }
    }
  }

  if (MidiClock.state == 2) {
    merge = 0;
  }

  uint8_t device_bit = 1;
  for (i = 0; i < NUM_DEVS; ++i, device_bit <<= 1) {
    if (elektron_devs[i] != nullptr) {
      if (save_dev_mask & device_bit) {
        if (merge > 0) {
          // DEBUG_PRINTLN(F("fetching pattern"));
          // DEBUG_PRINTLN(readpattern);
          if (!elektron_devs[i]->getBlockingPattern(readpattern)) {
            // DEBUG_PRINTLN(F("could not receive pattern"));
            save_dev_mask &= (uint8_t)~device_bit;
            ok = false;
            continue;
          }
          ElektronPattern *p = (ElektronPattern*) elektron_devs[i]->getPattern();
          if (p->isEmpty()) {
            save_dev_mask &= (uint8_t)~device_bit;
            ok = false;
            continue;
          }
          if (!elektron_devs[i]->getBlockingKit(p->getKit())) {
            // DEBUG_PRINTLN(F("could not receive kit"));
            save_dev_mask &= (uint8_t)~device_bit;
            ok = false;
            continue;
          }
        } else {
          if (elektron_devs[i]->canReadWorkspaceKit()) {
            if (!elektron_devs[i]->getWorkSpaceKit()) {
              // DEBUG_PRINTLN(F("could not receive kit"));
              save_dev_mask &= (uint8_t)~device_bit;
              ok = false;
              continue;
            }
          } else if (elektron_devs[i]->canReadKit()) {
            auto kit = elektron_devs[i]->getCurrentKit();
            elektron_devs[i]->saveCurrentKit(kit);
            if (!elektron_devs[i]->getBlockingKit(kit)) {
              // DEBUG_PRINTLN(F("could not receive kit"));
              save_dev_mask &= (uint8_t)~device_bit;
              ok = false;
              continue;
            }
          }
        }
        if (MidiClock.state == 2) {
          elektron_devs[i]->updateKitParams();
        } else {
          elektron_devs[i]->undokit_sync();
        }
      }
    }
  }

  GridRowHeader row_headers[NUM_GRIDS];
  for (uint8_t n = 0; n < NUM_GRIDS; n++) {
    if (!proj.read_grid_row_header(&row_headers[n], row, n)) {
      return false;
    }
  }

  for (i = 0; i < NUM_SLOTS; i++) {
    if (slot_select_array[i] > 0) {

      GridDeviceTrack *gdt = get_grid_dev_track(i);
      if (gdt == nullptr || gdt->device_idx >= NUM_DEVS) {
        ok = false;
        continue;
      }
      GridIndex grid_idx = i >> 4;
      GridColumn track_idx = i & 0xF;
      uint8_t device_idx = gdt->device_idx;
      bool online = (devs[device_idx] != nullptr);
      // If save_dev_tracks[dev_idx] turns false, it means getBlockingKit
      // has failed, so we just skip this device.

      if (!(save_dev_mask & device_mask_bit(device_idx))) {
        ok = false;
        continue;
      }

      // Preserve existing link settings before save.
      GridLink saved_link;
      TrackLoadFadeData saved_load_fade;
      saved_load_fade.init();
      if (row_headers[grid_idx].track_type[track_idx] != EMPTY_TRACK_TYPE) {
        auto *loaded_existing = empty_track.load_from_grid_512(i, row);
        if (loaded_existing == nullptr) {
          ok = false;
          continue;
        }
        saved_link = loaded_existing->link;
        const TrackLoadFadeData *existing_load_fade =
            loaded_existing->load_fade_data();
        if (existing_load_fade != nullptr) {
          saved_load_fade = *existing_load_fade;
        }
      } else {
        GridTrackStorageHeader existing_header;
        if (proj.read_grid(&existing_header, sizeof(existing_header), i, row)) {
          saved_link = existing_header.link;
        } else {
          saved_link.init(row);
        }
      }
      auto pdevice_track =
          ((DeviceTrack *)&empty_track)->init_track_type(gdt->track_type);
      pdevice_track->link = saved_link;
      TrackLoadFadeData *load_fade = pdevice_track->load_fade_data();
      if (load_fade != nullptr) {
        *load_fade = saved_load_fade;
      }
      if (pdevice_track->store_in_grid(i, row, gdt->seq_track, merge,
                                       online)) {
        row_headers[grid_idx].update_model(
            track_idx, pdevice_track->get_model(), gdt->track_type);
        saved_grid_mask |= (uint8_t)(1 << grid_idx);
      } else {
        ok = false;
      }
    }
  }

  const char *row_name = shared_row_name(elektron_devs, save_dev_mask);

  if (saved_grid_mask && row_headers[0].name[0] == '\0' &&
      row_name != nullptr) {
    copy_row_name(row_headers[0], row_name);
  }
  inherit_grid_x_row_name(row_headers);

  uint8_t grid_bit = 1;
  for (uint8_t n = 0; n < NUM_GRIDS; n++, grid_bit <<= 1) {
    if (saved_grid_mask & grid_bit) {
      row_headers[n].active = true;
    }
    if (!proj.write_grid_row_header(&row_headers[n], row, n)) {
      ok = false;
    }
    if (!proj.sync_grid(n)) {
      ok = false;
    }
  }
  grid_page.reload_slot_models = false;
  return ok;
}

void MCLActions::row_update(GridSlot last_slot) {
  if (last_slot != 255) {
    //grid_task.last_active_row = grid_task.last_active_row;
    bool chain_behaviour = is_grid_chain_load_mode(chains[last_slot].mode);
    grid_task.next_active_row =
        chain_behaviour ? links[last_slot].row : grid_task.last_active_row;
    grid_task.chain_behaviour = chain_behaviour;
    grid_task.row_update();
  }
}

void MCLActions::load_tracks(uint8_t *slot_select_array,
                             GridRow *_row_array, uint8_t load_mode,
                             GridSlot load_offset
#if MCL_FEATURE_HOST_LOAD_FADE_SEEK
                             ,
                             bool immediate,
                             bool allow_prestart_fades
#endif
                             ) {
  // DEBUG_PRINT_FN();
  ElektronDevice *elektron_devs[2] = {
      device_manager.primary_device()->asElektronDevice(),
      device_manager.secondary_device()->asElektronDevice(),
  };
  if (load_mode == 255) {
    load_mode = mcl_cfg.load_mode;
  }
#if MCL_FEATURE_HOST_LOAD_FADE_SEEK
  if (immediate && load_mode != LOAD_ARRANG) {
    load_mode = LOAD_MANUAL;
  }
#endif
  if (load_mode != LOAD_MANUAL
#if MCL_FEATURE_HOST_ARRANGER
      && load_mode != LOAD_ARRANG
#endif
      ) {
    load_offset = 255;
  }
  if (load_offset == 255) {
    // A Manual or Auto load for a column whose chain hops before the load's
    // point waits (deferred_rows), so the chain keeps going until then. Any
    // load for a column replaces the one waiting there. A load with a
    // destination offset (DEST) loads as before.
    const uint8_t q = get_quant();
    const bool may_defer =
        MidiClock.state == 2 && q != QUANT_LEN &&
        (load_mode == LOAD_MANUAL || load_mode == LOAD_AUTO)
#if MCL_FEATURE_HOST_LOAD_FADE_SEEK
        && !immediate
#endif
        ;
    const uint16_t load_point = may_defer ? quant_load_point(q) : 0;
    bool deferred = false;
    bool loading = false;
    for (uint8_t n = 0; n < NUM_SLOTS; ++n) {
      if (slot_select_array[n] == 0) {
        continue;
      }
      deferred_rows[n] = 255;
      if (may_defer && row_is_loadable(_row_array[n]) &&
          chain_hops_before(n, load_point)) {
        deferred_rows[n] = _row_array[n];
        deferred_mode = load_mode;
        slot_select_array[n] = 0;
        deferred = true;
        continue;
      }
      loading = true;
    }
    // Every slot waits behind its chain: nothing to load now.
    if (deferred && !loading) {
      return;
    }
  }
#if MCL_FEATURE_HOST_ARRANGER
  if (load_mode != LOAD_ARRANG) {
    if (mcl_arrangement.releasePlaybackTracks(
            selected_destination_mask(slot_select_array, load_offset))) {
      sps_host_arr_bridge.notifyDirty(0xFF, (uint8_t)spsarr::DIRTY_ACTIVE);
    }
  }
#endif
  GridRow row_array[NUM_SLOTS];
  uint8_t cache_track_array[NUM_SLOTS];
  if (load_mode == LOAD_QUEUE) {
    memset(cache_track_array, 0, sizeof(cache_track_array));
  }
  bool recache = false;
  GridSlot last_slot = 255;
#if MCL_GRID_IO_PANEL
  GridSlot first_slot = 255;
#endif
  for (uint8_t n = 0; n < NUM_SLOTS; ++n) {
    if (slot_select_array[n] == 0) { continue; }

    GridDeviceTrack *gdt = get_grid_dev_track(n);

    if (gdt == nullptr) { continue; }

    row_array[n] = _row_array[n];
    if (!row_is_loadable(row_array[n])) {
      slot_select_array[n] = 0;
      continue;
    }
#if MCL_GRID_IO_PANEL
    // FADE picks each column's direction now, while the column still shows
    // what it plays.
    if (first_slot == 255) {
      first_slot = n;
    }
    GridSlot dst = load_offset == 255 ? n : n - first_slot + load_offset;
    if (dst < NUM_SLOTS) {
      load_fade_dir[dst] = pick_fade_dir(dst, row_array[n], load_mode);
    }
#endif

    if (load_mode == LOAD_QUEUE) {
      chains[n].add(row_array[n], get_chain_length());
      if (chains[n].num_of_links > 1) {
        slot_select_array[n] = 0;
        if (chains[n].num_of_links == 2) {
          cache_track_array[n] = 1;
          recache = true;
          last_slot = n;
        }
      }
    } else {
      chains[n].init();
    }
    chains[n].mode = load_mode;
  }

  if (MidiClock.state == 2
#if MCL_FEATURE_HOST_LOAD_FADE_SEEK
      && !immediate
#endif
      ) {
    manual_transition(slot_select_array, row_array, load_offset);
    return;
  }

  if (load_offset != 255) { recache = false; }

#if MCL_FEATURE_HOST_LOAD_FADE_SEEK
  if (!immediate) {
#endif
  for (uint8_t i = 0; i < NUM_DEVS; ++i) {
    if (elektron_devs[i] != nullptr &&
        elektron_devs[i]->canReadWorkspaceKit()) {
      elektron_devs[i]->getBlockingKit(0x7F);
    }
  }
#if MCL_FEATURE_HOST_LOAD_FADE_SEEK
  }
#endif
  if (recache) {
    bool gui_update = false;
    cache_next_tracks(cache_track_array, gui_update);
    row_update(last_slot);
  } else {
#if MCL_FEATURE_HOST_ARRANGER_RECORD_HOOKS
    bool record_arranger_clips =
        load_mode != LOAD_ARRANG && mcl_arrangement.automationRecordArmed();
#endif
    send_tracks_to_devices(slot_select_array, row_array, load_offset
#if MCL_FEATURE_HOST_LOAD_FADE_SEEK
                           ,
                           allow_prestart_fades
#endif
#if MCL_FEATURE_HOST_ARRANGER_RECORD_HOOKS
                           ,
                           record_arranger_clips
#endif
                           );
  }
}

void MCLActions::stage_track(DeviceTrack *track, GridColumn index, GridSlot slot) {
#ifdef __AVR__
  // A 64-byte machine or 41-byte FX fill can occupy the wire for up to
  // 2.56 ms at Turbo 8x. Both use the same conservative window.
  // Give a buffered trigger the next tick. Leave interrupts enabled and
  // bound the foreground wait in case the external clock stops.
  if ((track->active == MD_TRACK_TYPE || track->active == MDFX_TRACK_TYPE) &&
      MidiClock.isStarted()) {
    constexpr uint8_t assignment_ticks = 14;  // 5 kHz, including rounding
    constexpr uint8_t clock_slack = 5;        // allow a late F8
    // Both inputs are 16 bits. Only the snapshot excludes interrupts.
    LOCK();
    const uint8_t deadline = MidiClock.div192_time + clock_slack;
    const bool pending = MDSeqTrack::md_trig_mask != 0;
    CLEAR_LOCK();
    // MDX is also busy decoding the locks and building the triggered
    // frame. Hold inactive data for at most part of this one tick.
    const bool protect = MD.x20();
    // Ten ms at 5 kHz covers the SYN01 lock burst and the first frame.
    // The next tick updates the hint. The loop limit covers a stopped clock.
    constexpr uint8_t release = 50;
    uint16_t limit = 8192;
    do {
      const uint8_t at = MidiClock.div192th_countdown;
      if ((!pending || uint8_t(deadline - at) > assignment_ticks + clock_slack) &&
          (!protect || !mcl_seq.md_trig_playing || at >= release)) break;
    } while (--limit);
  }
#endif
  track->transition_cache(index, slot);
}

void MCLActions::collect_tracks(uint8_t *slot_select_array,
                                GridRow *row_array, GridSlot load_offset) {

  GridSlot first_slot = 255;
  for (uint8_t n = 0; n < NUM_SLOTS; ++n) {

    if (slot_select_array[n] == 0) { continue; }
    if (first_slot == 255) { first_slot = n; }

    GridSlot dst = n;
    if (load_offset != 255) {
      dst = n - first_slot + load_offset;
      if (dst >= NUM_SLOTS) {
        slot_select_array[n] = 0;
        continue;
      }
    }

    GridDeviceTrack *gdt = get_grid_dev_track(n);
    GridColumn track_idx_dst = dst & 0xF;

    GridDeviceTrack *gdt_dst = get_grid_dev_track(dst);

    if (gdt == nullptr || gdt_dst == nullptr || (gdt->track_type != gdt_dst->track_type)) {
      // Ignore slots that are not device supported.
      slot_select_array[n] = 0;
      continue;
    }
    GridRow row = row_array[n];
    if (!row_is_loadable(row)) {
      slot_select_array[n] = 0;
      continue;
    }
    EmptyTrack scratch;
    bool rebuilt = false;
    auto *device_track =
        load_and_prepare_track(n, row, gdt->track_type,
                               gdt_dst->seq_track, track_idx_dst, rebuilt,
                               scratch, -1, dst);

    if (device_track == nullptr) {
      send_machine[dst] = 0;
      continue;
    }

    const bool load_sound = !rebuilt && device_track->load_sound();
    if (!load_sound) {
      device_track->restore_sound_from_mem_if_type(gdt_dst->mem_slot_idx,
                                                   gdt_dst->track_type);
      send_machine[dst] = 0;
    } else {
      if (load_offset != 255) {
        device_track->on_copy(n & 0xF, track_idx_dst, false);
      }
      stage_track(device_track, track_idx_dst, dst);
      send_machine[dst] = 1;
    }

    apply_host_runtime_clip_for_row(dst, row, device_track);
    uint16_t fade_elapsed = clear_runtime_fade_elapsed(device_track);
    device_track->store_in_mem(gdt_dst->mem_slot_idx);
    restore_runtime_fade_elapsed(device_track, fade_elapsed);
  }
}

void MCLActions::manual_transition(uint8_t *slot_select_array,
                                   GridRow *row_array, GridSlot load_offset) {
  // DEBUG_PRINT_FN();
  uint8_t q = get_quant();

  // DEBUG_CHECK_STACK();

  collect_tracks(slot_select_array, row_array, load_offset);
#if MCL_GRID_IO_PANEL
  // The slots this load reaches, for OUTIN once their load points are set.
  uint8_t loaded[NUM_SLOTS] = {0};
#endif

  uint16_t next_step = q == QUANT_LEN ? UINT16_MAX : quant_load_point(q);

  bool increase_loops = 0;

  bool recalc_latency = true;
  ////DEBUG_PRINTLN(F("manual trans"));
  GridSlot first_slot = 255;
again:
  bool found = false;
  GridRow row = grid_task.next_active_row;

  for (uint8_t n = 0; n < NUM_SLOTS; n++) {

      if (slot_select_array[n] == 0) { continue; }

      if (first_slot == 255) { first_slot = n; }

      GridSlot dst = n;
      if (load_offset != 255) {
        dst = n - first_slot + load_offset;
        if (dst >= NUM_SLOTS) {
          slot_select_array[n] = 0;
          continue;
        }
      }
      row = row_array[n];
      if (q == 255) {

        GridDeviceTrack *gdt_dst = get_grid_dev_track(dst);

        if (gdt_dst != nullptr) {
          transition_level[dst] = 0;
          if (increase_loops) {
            if (next_transitions[dst] == next_transition) {
              DEBUG_PRINTLN(F("increasing loops"));
              links[dst].loops++;
            }
          }
          else {
            links[dst].loops = 1;
          }
          links[dst].set_speed(gdt_dst->seq_track->speed);
          links[dst].length = gdt_dst->seq_track->length;
          links[dst].row = row;

          LOCK();
          uint8_t cur_step_count = gdt_dst->seq_track->step_count;
          uint8_t cur_mod12_counter = gdt_dst->seq_track->mod12_counter;
          uint16_t cur_div16th_counter = MidiClock.div16th_counter;
          CLEAR_LOCK();

          next_transitions[dst] = cur_div16th_counter - ((uint16_t)cur_step_count *
                                gdt_dst->seq_track->get_speed_multiplier_int() / 12 + cur_mod12_counter / 12);

          bool ignore_chain_settings = true;
          bool ignore_overflow = true;
          calc_next_slot_transition(dst, ignore_chain_settings, ignore_overflow);

          if (!found || MidiClock.clock_less_than(next_transitions[dst], next_step)) {
            found = true;
            next_step = next_transitions[dst];
          }
        }
      } else {
        set_pending_load(dst, row, next_step);
        found = true;
        // if (grid_page.active_slots[n] < 0) {
        DEBUG_PRINT(F("slot man trans "));
        DEBUG_PRINT(dst);
        DEBUG_PRINT(F(" "));
        DEBUG_PRINTLN(next_transitions[dst]);
        // }
      }
#if MCL_GRID_IO_PANEL
      loaded[dst] = 1;
#endif
      grid_page.set_slot_pending(dst, load_offset == 255 ? SLOT_PENDING
                                                         : SLOT_OFFSET_LOAD);
  }

  calc_next_transition();

  if (recalc_latency) {
    calc_latency();
  }

  DEBUG_PRINTLN(F("NEXT STEP"));
  DEBUG_PRINTLN(next_step);
  DEBUG_PRINTLN(next_transition);
  DEBUG_PRINTLN(MidiClock.div16th_counter);

  // Only move the slots we are loading.
  if (found && transition_pending && next_transition == next_step) {
#if defined(__AVR__)
    // GridTask starts the load one tick before its transmission budget.
    // Compare the same clock in ticks. Rounding seven ticks to two
    // 32nd notes can move a ready load a whole quantization interval.
    const uint32_t point = MidiClock.div16th_to_div192(next_step);
    LOCK();
    const uint32_t now = MidiClock.div192th_counter;
    CLEAR_LOCK();
    if (MidiClock.clock_diff_div192(now, point) <= div192th_total_latency) {
#else
    const uint16_t ticks = MidiClock.div192th_ticks_per_16th() / 2u;
    const uint16_t half = ticks ? ticks : 6u;
    const uint16_t guard = div192th_total_latency ?
        1u + (div192th_total_latency - 1u) / half : 0u;
    LOCK();
    const uint32_t now = MidiClock.div32th_counter;
    CLEAR_LOCK();
    const uint16_t ahead = next_step - uint16_t(now >> 1);
    if (ahead <= ((guard + (now & 1u)) >> 1)) {
#endif
      if (q == 255) {
        // Recompute the earliest selected slot on the next pass.
        increase_loops = 1;
      } else {
        // DEBUG_PRINTLN(F("try again"));
        next_step += q;
      }
      recalc_latency = false;
      goto again;
    }
  }

  // Announce only the settled selection, once per request.
  grid_task.next_active_row = row;
  grid_task.chain_behaviour = false;
  grid_task.row_update();

#if MCL_FEATURE_HOST_ARRANGER
  sps_host_arr_bridge.notifyDirty(0xFF, (uint8_t)spsarr::DIRTY_ACTIVE);
#endif

#if MCL_GRID_IO_PANEL
  // OUTIN, now the load points are settled (holding slots back inside the
  // retry above kept it from ever finding a later load point): each MD
  // slot fades out from its load point and switches when that ends, then
  // fades in. A slot a later non-OUTIN load takes over is let go.
  bool held = false;
  for (uint8_t dst = 0; dst < NUM_SLOTS; dst++) {
    if (loaded[dst] && hold_outin(dst)) {
      held = true;
    }
  }
  if (held) {
    calc_next_transition();
    calc_latency();
  }
#endif
}

bool MCLActions::load_track_immediate(GridRow row, GridSlot i, GridSlot dst,
                                      GridDeviceTrack *gdt_dst,
                                      uint8_t *send_masks
#if MCL_FEATURE_HOST_LOAD_FADE_SEEK
                                      ,
                                      TrackLoadFadeData *load_fade_out,
                                      uint8_t *load_fade_valid_out,
                                      bool allow_prestart_fade
#endif
                                      ) {
#if MCL_FEATURE_HOST_LOAD_FADE_SEEK
  (void)allow_prestart_fade;
  if (load_fade_valid_out != nullptr) {
    *load_fade_valid_out = 0;
  }
#endif
  GridColumn track_idx_dst = dst & 0xF;
  EmptyTrack scratch;
  bool rebuilt = false;
  auto *ptrack = load_and_prepare_track(i, row, gdt_dst->track_type,
                                        gdt_dst->seq_track, track_idx_dst,
                                        rebuilt, scratch, dst, dst);

  if (ptrack == nullptr) {
    // DEBUG_PRINTLN(F("bad read"));
    return false;
  } // read failure

  apply_host_runtime_clip_for_row(dst, row, ptrack);
  const bool load_sound = !rebuilt && ptrack->load_sound();
  if (!load_sound) {
    ptrack->restore_sound_from_mem_if_type(gdt_dst->mem_slot_idx,
                                           gdt_dst->track_type);
    ptrack->load_immediate_cleared(track_idx_dst, gdt_dst->seq_track);
  } else {
    send_masks[dst] = 1;
    if (i != dst) {
      ptrack->on_copy(i & 0xF, track_idx_dst, false);
    }
#if MCL_FEATURE_HOST_ARRANGER
    // Stopped user recalls retain the 4.70 normalized-level behavior. Arranger
    // and running immediate loads leave the live mixer level in control.
    const bool restore_stored_level =
        MidiClock.state != 2 && chains[i].mode != LOAD_ARRANG;
    if (restore_stored_level) {
      ptrack->load_immediate(track_idx_dst, gdt_dst->seq_track);
    } else {
      ptrack->load_immediate_preserve_level(track_idx_dst,
                                            gdt_dst->seq_track);
    }
#else
    ptrack->load_immediate(track_idx_dst, gdt_dst->seq_track);
#endif
  }

  uint16_t fade_elapsed = clear_runtime_fade_elapsed(ptrack);
  ptrack->store_in_mem(gdt_dst->mem_slot_idx);
  restore_runtime_fade_elapsed(ptrack, fade_elapsed);
#if MCL_FEATURE_HOST_LOAD_FADE_SEEK
  if (load_fade_out != nullptr && load_fade_valid_out != nullptr) {
    if (const TrackLoadFadeData *fade = ptrack->load_fade_data()) {
      *load_fade_out = *fade;
      *load_fade_valid_out = 1;
    }
  }
#endif
#if !MCL_FEATURE_HOST_LOAD_FADE_SEEK
  start_load_fade_at(dst, ptrack->load_fade_data(), MidiClock.div192th_counter);
#endif
  return true;
}

void MCLActions::swap_mute_states(uint8_t *mute_states) {
  for (uint8_t i = 0; i < NUM_SLOTS; ++i) {
    if (mute_states[i] == 255) { continue; }
    GridDeviceTrack *gdt_dst = get_grid_dev_track(i);
    if (gdt_dst != nullptr) {
      uint8_t mute_state = gdt_dst->seq_track->mute_state;
      gdt_dst->seq_track->mute_state = mute_states[i];
      mute_states[i] = mute_state;
    }
  }
}

void MCLActions::send_tracks_to_devices(uint8_t *slot_select_array,
                                        GridRow *row_array, GridSlot load_offset
#if MCL_FEATURE_HOST_LOAD_FADE_SEEK
                                        ,
                                        bool allow_prestart_fades
#endif
#if MCL_FEATURE_HOST_ARRANGER_RECORD_HOOKS
                                        ,
                                        bool record_arranger_clips
#endif
                                        ) {
  // DEBUG_PRINT_FN();
  // Unsupported slots are cleared from slot_select_array before cache refresh.

  MidiDevice *devs[2];
  device_manager.get_devices(devs);

  uint8_t send_masks[NUM_SLOTS] = {0};
#if MCL_FEATURE_HOST_LOAD_FADE_SEEK
  TrackLoadFadeData load_fades[NUM_SLOTS];
  uint8_t load_fade_valid[NUM_SLOTS] = {0};
#endif
  uint8_t mute_states[NUM_SLOTS];
  memset(mute_states, 255, sizeof(mute_states));

  GridRow row = 0;

  // DEBUG_PRINTLN(F("send tracks 1"));
  // DEBUG_PRINTLN((int)SP);
  // DEBUG_CHECK_STACK();

  GridSlot last_slot = 255;
  GridSlot first_slot = 255;
  GridRow current_row = grid_page.getRow();
  bool any_loaded = false;
#if MCL_FEATURE_HOST_ARRANGER_RECORD_HOOKS
  bool record_dirty = false;
  uint32_t record_start_q12 =
      record_arranger_clips ? mcl_actions_current_q12() : 0;
#endif
  for (uint8_t i = 0; i < NUM_SLOTS; i++) {

    if (slot_select_array[i] == 0) { continue; }

    if (first_slot == 255) { first_slot = i; }

    GridDeviceTrack *gdt = get_grid_dev_track(i);

    GridSlot dst = i;
    if (load_offset != 255) {
      dst = i - first_slot + load_offset;
      if (dst >= NUM_SLOTS) {
        slot_select_array[i] = 0;
        continue;
      }
    }
    GridDeviceTrack *gdt_dst = get_grid_dev_track(dst);

    if (gdt == nullptr || gdt_dst == nullptr || (gdt->track_type != gdt_dst->track_type)) { slot_select_array[i] = 0; continue; }

    row = row_array ? row_array[i] : current_row;
    if (!row_is_loadable(row)) {
      slot_select_array[i] = 0;
      continue;
    }
    last_slot = dst;

    grid_page.active_slots[dst] = load_offset == 255 ? row : SLOT_OFFSET_LOAD;

    // DEBUG_DUMP("here");
    // DEBUG_DUMP(row);

    if (!load_track_immediate(row, i, dst, gdt_dst, send_masks
#if MCL_FEATURE_HOST_LOAD_FADE_SEEK
                              ,
                              &load_fades[dst], &load_fade_valid[dst],
                              allow_prestart_fades
#endif
                              )) {
      slot_select_array[i] = 0;
    } else {
      any_loaded = true;
#if MCL_FEATURE_HOST_ARRANGER_RECORD_HOOKS
      if (record_arranger_clips &&
          mcl_arrangement.recordGridSlotLoad(dst, i, row, record_start_q12)) {
        record_dirty = true;
      }
#endif
      mute_states[dst] = SEQ_MUTE_ON;
    }
  }

  if (!any_loaded) {
    return;
  }
#if MCL_FEATURE_HOST_ARRANGER_RECORD_HOOKS
  if (record_dirty) {
    sps_host_arr_bridge.notifyDirty(0xFF, (uint8_t)spsarr::DIRTY_ARRANGEMENT);
  }
#endif

  // Performance slots load after device tracks and may change their mutes.
  // Snapshot only after every selected slot has finished loading.
  swap_mute_states(mute_states);

  /*Send the encoded kit to the devices via sysex*/
  uint16_t myclock = read_clock_ms();
  uint16_t latency_ms = 0;

  GridRowHeader row_header;

#if defined(__AVR__)
  proj.read_grid_row_header(&row_header, row, 0);
  if (mcl_cfg.uart2_prg_out > 0) {
    mcl_seq.secondary_output->sendProgramChange(mcl_cfg.uart2_prg_out - 1,
                                                row);
  }
#else
  GridRow header_row = row < GRID_LENGTH ? row : current_row;
  if (header_row >= GRID_LENGTH) {
    header_row = 0;
  }
  proj.read_grid_row_header(&row_header, header_row, 0);

  if (mcl_cfg.uart2_prg_out > 0) {
    mcl_seq.secondary_output->sendProgramChange(mcl_cfg.uart2_prg_out - 1,
                                                header_row);
  }
#endif

  for (uint8_t i = 0; i < NUM_DEVS; ++i) {
    auto elektron_dev = devs[i]->asElektronDevice();
    if (elektron_dev != nullptr) {

      char *dst = elektron_dev->getKitName();
      if (dst != nullptr) {
        if (row_header.active) {
          uint8_t len = elektron_dev->sysex_protocol.kitname_length;
          strncpy(dst, row_header.name, len);
          m_toupper(dst);
          dst[len - 1] = '\0';
        } else {
          strcpy_P(dst, mclstr_new_kit);
        }
        // DEBUG_PRINTLN(F("SEND NAME"));
        // DEBUG_PRINTLN(dst);
      }
      uint16_t deviceLatency =
          elektron_dev->sendKitParams(send_masks + i * GRID_WIDTH);
      latency_ms += deviceLatency;
    }
  }

  // note, do not re-enter grid_task -- stackoverflow

#if MCL_FEATURE_HOST_LOAD_FADE_SEEK
  uint32_t load_fade_start_clock = MidiClock.div192th_counter;
#endif
  while (clock_diff(myclock, read_clock_ms()) < latency_ms) {
    platform_wait_poll();
  }

#if MCL_FEATURE_HOST_LOAD_FADE_SEEK
  for (uint8_t n = 0; n < NUM_SLOTS; n++) {
    if (load_fade_valid[n] == 0) {
      continue;
    }
    start_load_fade_at(n, &load_fades[n], load_fade_start_clock,
                       allow_prestart_fades);
  }
#else
  // The kit has gone out: fades armed by this load set their starting levels.
  TrackLoadFadeRunner::prime(mcl_seq.primary_output, mcl_seq.secondary_output);
#endif

  swap_mute_states(mute_states);
  /*All the tracks have been sent so clear the write queue*/
  write_original = 0;

  // if ((mcl_cfg.load_mode == 0) || (mcl_cfg.load_mode == LOAD_MANUAL)) {
  //   next_transition = (uint16_t)-1;
  //   return;
  // }

  // Cache
  // DEBUG_CHECK_STACK();

  if (load_offset == 255) {
  bool gui_update = false;
  cache_next_tracks(slot_select_array, gui_update);

  // in_sysex = 0;

    for (uint8_t n = 0; n < NUM_SLOTS; n++) {
      if ((slot_select_array[n] == 0) || (grid_page.active_slots[n] == SLOT_DISABLED)) { continue; }
        GridDeviceTrack *gdt = get_grid_dev_track(n);
        if (gdt != nullptr) {
          transition_level[n] = 0;
          LOCK();
          const uint16_t now = MidiClock.div16th_counter;
          const uint8_t step = gdt->seq_track->step_count;
          CLEAR_LOCK();
          next_transitions[n] = now -
              (uint16_t(step) * gdt->seq_track->get_speed_multiplier_int() / 12);
          transition_offsets[n] = 0;
          calc_next_slot_transition(n);
        }
    }
  }

  grid_task.last_active_row = row;
  grid_task.next_active_row = row;
  grid_task.chain_behaviour = false;
  row_update(last_slot);
  calc_next_transition();
  calc_latency();
}

static inline void apply_queue_link_length(GridLink &link, GridChain &chain,
                                           GridDeviceTrack *gdt) {
  uint8_t chain_len = chain.get_length();
  if (chain_len == QUANT_LEN) {
    if (link.loops == 0) {
      link.loops = 1;
    }
    return;
  }

  link.loops = 1;
  uint8_t length =
      (uint16_t)chain_len * 12 / gdt->seq_track->get_speed_multiplier_int();
  link.length = length ? length : 1;
}

void MCLActions::update_chain_links(GridSlot n, GridDeviceTrack *gdt) {

   if (chains[n].is_mode_queue()) {
      apply_queue_link_length(links[n], chains[n], gdt);
      //if (links[n].length == 0) { links[n].length = 16; }
      chains[n].inc();
      links[n].row = chains[n].get_row();
      if (links[n].row == 255) {
        setLed2();
      }
    }
}

void MCLActions::cache_track(GridSlot n, GridDeviceTrack* gdt, GridColumn track_idx) {
  EmptyTrack scratch;
  send_machine[n] = 0;
  bool rebuilt = false;
  auto *ptrack =
      load_and_prepare_track(n, links[n].row, gdt->track_type,
                             gdt->seq_track, track_idx, rebuilt, scratch);
  if (ptrack == nullptr) {
    return;
  }
  clear_host_runtime_private_source_for_row(n, links[n].row);

  const bool load_sound = !rebuilt && ptrack->load_sound();
  if (!load_sound) {
    ptrack->restore_sound_from_mem_if_type(gdt->mem_slot_idx,
                                           gdt->track_type);
  } else if (ptrack->get_sound_data_ptr() && ptrack->get_sound_data_size()) {
    DEBUG_PRINTLN(F("comparing sound"));
    if (ptrack->memcmp_sound(gdt->mem_slot_idx) != 0) {
      DEBUG_PRINTLN(F("no match"));
      stage_track(ptrack, track_idx, n);
      send_machine[n] = 1;
    }
  }

  ptrack->store_in_mem(gdt->mem_slot_idx);
}


// How close to a deadline, in 192nd ticks, the UI may still be given a loop
// pass. A pass can run long (a page draw, a key handler), and one that runs
// past the deadline makes the load late. One second is tempo * 0.8 ticks, so
// 80 ms is tempo * 64 / 1000. On the AVR every pass used to take another
// 12 ms to send its frame; that is gone, so its margin is 69 ms (55). The
// longest page draw measured is 30 ms.
#if defined(__AVR__)
#define UI_PASS_MARGIN 55
#else
#define UI_PASS_MARGIN 64
#endif

uint32_t MCLActions::ui_pass_margin() {
  uint16_t tempo_uint = (uint16_t)MidiClock.get_tempo();
  return MidiClock.scale_legacy_div192_to_current(
      ((uint32_t)tempo_uint * UI_PASS_MARGIN + 999) / 1000);
}

void MCLActions::cache_next_tracks(uint8_t *slot_select_array,
                                   bool gui_update) {

  uint32_t gui_threshold = ui_pass_margin();

  uint8_t n = NUM_SLOTS;

  while (n--) {
    if (slot_select_array[n] == 0)
      continue;

    GridDeviceTrack *gdt = get_grid_dev_track(n);

    if (gdt == nullptr || gdt->seq_track == nullptr)
      continue;

    //Assume next transition is 2 steps away.
    uint32_t next = MidiClock.div16th_to_div192(
                        (uint32_t)next_transition + 2u) -
                    1u;

    bool cache_wait_timed_out = false;
    bool queue_mode = chains[n].is_mode_queue();
    while ((gdt->seq_track->count_down && !gdt->seq_track->cache_loaded && (MidiClock.state == 2))) {
      platform_poll();
      handleIncomingMidi();
      uint32_t counter = MidiClock.div192th_counter;
      uint32_t diff = MidiClock.clock_diff_div192(counter, next);
      if (diff == 0 || counter >= next) {
        cache_wait_timed_out = true;
        break;
      }
      if (gui_update && diff > gui_threshold) {
         mcl.loop();
      }
    }

    if (cache_wait_timed_out && gdt->seq_track->count_down &&
        !gdt->seq_track->cache_loaded && MidiClock.state == 2) {
      if (queue_mode && grid_page.active_slots[n] < GRID_LENGTH) {
        apply_queue_link_length(links[n], chains[n], gdt);
        links[n].row = grid_page.active_slots[n];
        send_machine[n] = 0;
      }
      continue;
    }

    update_chain_links(n, gdt);

    // A load waiting behind this column's chain takes the cache this hop
    // fills, once the chain's next hop is not before the load's point. The
    // column is then no longer hopping: the handler's recalculation, which
    // would end a Manual column's pending transition, leaves it alone.
    if (deferred_rows[n] != 255 && take_deferred_load(n)) {
      slot_select_array[n] = 0;
    }

    if (links[n].row >= GRID_LENGTH ||
        links[n].row == grid_page.active_slots[n] || links[n].loops == 0)
      continue;

    cache_track(n, gdt, n & 0xF);
  }
}

void MCLActions::calc_next_slot_transition(GridSlot n,
                                           bool ignore_chain_settings,
                                           bool ignore_overflow) {
 DEBUG_PRINTLN(F("calc_next_slot_transition"));
   if (!ignore_chain_settings) {
    switch (chains[n].mode) {
    case LOAD_QUEUE: {
      break;
    }
    case LOAD_AUTO: {
      if (links[n].loops == 0) {
        transition_offsets[n] |= NO_TRANSITION;
        return;
      }
      break;
    }
    case LOAD_MANUAL: {
      transition_offsets[n] |= NO_TRANSITION;
      return;
    }
#if MCL_FEATURE_HOST_ARRANGER
    case LOAD_ARRANG: {
      transition_offsets[n] |= NO_TRANSITION;
      return;
    }
#endif
    }
  }

  // next transition[n] already valid, use this.
  if (!ignore_overflow && ((transition_offsets[n] & NO_TRANSITION) ||
                           next_transitions[n] > next_transition)) {
    return;
  }

  GridDeviceTrack *gdt = get_grid_dev_track(n);
  if (gdt == nullptr) {
    DEBUG_PRINTLN(F("exit"));
    return;
  }
  uint16_t next_transitions_old = next_transitions[n];

  // Q12: loops * length * speed_int (where speed_int = speed_multiplier * 12)
  uint32_t len_q12 = (uint32_t)links[n].loops * links[n].length * gdt->seq_track->get_speed_multiplier_int();
  if (len_q12 < 12) {
      len_q12 = 48; // len = 4 in Q12
      transition_offsets[n] = 0;
  }

  uint16_t len_steps = len_q12 / 12;
  uint8_t len_substeps = len_q12 % 12;

  // Carry fractional steps as sub-step offset (0..11)
  transition_offsets[n] &= ~NO_TRANSITION;
  transition_offsets[n] += len_substeps;
  if (transition_offsets[n] >= 12) {
    transition_offsets[n] -= 12;
    len_steps++;
  }

  // DEBUG_DUMP(len - (uint16_t)(len));
  // DEBUG_DUMP(transition_offsets[n]);
  next_transitions[n] += len_steps;

  // Compare against one tick. A torn read at 0x00ff can add 256 steps.
  LOCK();
  const uint16_t now = MidiClock.div16th_counter;
  CLEAR_LOCK();
  while ((next_transitions[n] >= next_transitions_old) &&
         (next_transitions[n] < now)) {
    next_transitions[n] += len_steps;
  }

  DEBUG_PRINT(F("slot "));
  DEBUG_PRINT(n);
  DEBUG_PRINT(F(" "));
  DEBUG_PRINTLN(next_transitions[n]);
}

void MCLActions::calc_next_transition() {
  DEBUG_PRINTLN(F("calc_next_transition"));
  uint16_t soonest = UINT16_MAX;
  bool pending = false;
  for (uint8_t n = 0; n < NUM_SLOTS; ++n) {
    if (grid_page.active_slots[n] == SLOT_DISABLED || !links[n].loops ||
        (transition_offsets[n] & NO_TRANSITION)) continue;
    const uint16_t at = next_transitions[n];
    if (!pending || MidiClock.clock_less_than(at, soonest)) soonest = at;
    pending = true;
  }
  transition_pending = pending;
  next_transition = soonest;

  nearest_bar = next_transition / 16 + 1;
  nearest_bar = nearest_bar - (nearest_bar / 100) * 100;
  nearest_beat = next_transition % 4 + 1;
  // next_transition = next_transition % 16;

  DEBUG_PRINTLN(F("current_step"));
  DEBUG_PRINTLN(MidiClock.div16th_counter);
  DEBUG_PRINTLN(F("nearest step"));
  DEBUG_PRINTLN(next_transition);
}

void MCLActions::calc_latency() {
  EmptyTrack empty_track;

  MidiDevice *devs[2];
  device_manager.get_devices(devs);

#if defined(__AVR__)
  ElektronDevice *secondary_elektron =
      devs[1] != nullptr ? devs[1]->asElektronDevice() : nullptr;
#endif

  memset(dev_latency, 0, sizeof(dev_latency));

  bool send_dev[NUM_DEVS] = {0};

  uint16_t dev_load_penalty[NUM_DEVS] = {0};

#if !defined(__AVR__)
  constexpr uint32_t LOAD_DIVISOR = (10 * 1000);
#endif

  for (uint8_t i = 0; i < NUM_DEVS; i++) {
    if (devs[i] != nullptr && devs[i]->uart != nullptr) {
#if defined(__AVR__)
      dev_load_penalty[i] = devs[i]->uart->speed / 2500u;
#else
      dev_load_penalty[i] =
          (devs[i]->uart->speed * TRACK_MIN_LOAD_TIME) / LOAD_DIVISOR;
#endif
    }
  }

  for (uint8_t n = 0; n < NUM_SLOTS; n++) {
    if (grid_page.active_slots[n] == SLOT_DISABLED)
      continue;
    if (!(transition_offsets[n] & NO_TRANSITION) && next_transitions[n] == next_transition) {
      GridDeviceTrack *gdt = get_grid_dev_track(n);
      if (gdt == nullptr) {
        continue;
      }

      uint8_t device_idx = gdt->device_idx;
      if (device_idx >= NUM_DEVS) {
        continue;
      }

      if (send_machine[n] == 1) {
        GridColumn track_idx = n & 0xF;
        // Optimised, assume we dont need to read the entire object to calculate
        // latency.
        auto *ptrack = empty_track.load_from_mem(
            gdt->mem_slot_idx, gdt->track_type, GridTrack::STORAGE_HEADER_SIZE);
        //   uint16_t diff = clock_diff(old_clock, clock);
        if (ptrack == nullptr || !ptrack->is_active() ||
            gdt->track_type != ptrack->active) {
          continue;
        }
        dev_latency[device_idx].latency_bytes +=
            max(ptrack->calc_latency(track_idx), dev_load_penalty[device_idx]);
      }
      send_dev[device_idx] = true;
    }
  }

  #if defined(__AVR__)
  /* atmega2560 is not fast enough to pack elektron data at 8x turbo for Analog4 etc..
   * double the latency required */
  if (send_dev[1] && secondary_elektron != nullptr &&
      devs[1]->uart != nullptr && devs[1]->uart->speed >= 250000) {
    dev_latency[1].latency_bytes *= 2;
  }
  #endif

  // div192th_latency = ceil(tempo * 0.8 * latency_bytes * 10 / speed)
  //                  = ceil(tempo * 8 * latency_bytes / speed)
  uint16_t tempo_uint = (uint16_t)MidiClock.get_tempo();

  div192th_total_latency = 0;

  if (mcl_cfg.uart2_prg_out > 0) {
    send_dev[1] = true;
  }
  const uint32_t min_latency = MidiClock.scale_legacy_div192_to_current(6);
  for (uint8_t a = 0; a < NUM_DEVS; a++) {
    if (send_dev[a]) {
      if (devs[a] == nullptr || devs[a]->uart == nullptr ||
          devs[a]->uart->speed == 0) {
        continue;
      }
      uint32_t den = devs[a]->uart->speed;
      uint32_t num = (uint32_t)tempo_uint * 8 * dev_latency[a].latency_bytes;
      //Transimission Latency
      uint32_t latency = (num + den - 1) / den;
      latency = MidiClock.scale_legacy_div192_to_current(latency);

      //Load Latency
      //We need at least 6 sequencer ticks of latency to account for seq_track load_cache() functions
      //which are splayed over count_down duration
      //if (a == 0) {
      if (latency < min_latency) {
        latency = min_latency;
      }
      if (latency > 0xFFFFu) {
        latency = 0xFFFFu;
      }
      dev_latency[a].div192th_latency = (uint16_t)latency;

      uint32_t total_latency =
          (uint32_t)div192th_total_latency + dev_latency[a].div192th_latency;
      div192th_total_latency =
          total_latency > 0xFFFFu ? 0xFFFFu : (uint16_t)total_latency;
    }
  }
   DEBUG_PRINTLN(F("total latency"));
   DEBUG_PRINTLN(div192th_total_latency);
}

MCLActions mcl_actions;
