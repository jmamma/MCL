#include "GUI/Pages/Sequencer/SeqStepPage.h"
#include "GUI_hardware.h"
#include "GUI/Pages/Grid/GridPages.h"
#include "MCLDefines.h"
#include "MCLGUI.h"
#include "MCLStrings.h"
#include "MCLSysConfig.h"
#include "GUI/Pages/PageSelectPage.h"
#include "Sequencer/PtcGroups.h"
#include "GUI/Pages/Sequencer/SeqPages.h"
#include "Sequencer/SeqStepTrackRef.h"
#ifdef PLATFORM_TBD
#include "Devices/MidiSetup.h"
#endif
#include "Sequencer/MCLSeq.h"

// The Machinedrum's microtiming popup walks the conditions in the
// Octatrack's order, as MDX does: no condition, FILL !FILL PRE !PRE NEI !NEI
// 1ST !1ST 1SHOT, the probabilities rising from 10%, then 1:2 to 8:8. Most
// steps are to the next or previous id; these are the joins between runs,
// each {from, to} going forward.
static const uint8_t kCondJoins[][2] = {
    {SEQ_COND_100PCT, SEQ_COND_FILL},     {SEQ_COND_NOT_NEI, SEQ_COND_FIRST},
    {SEQ_COND_NOT_FIRST, SEQ_COND_ONESHOT}, {SEQ_COND_ONESHOT, SEQ_COND_10PCT},
    {SEQ_COND_90PCT, SEQ_COND_ITER_BASE}};

static uint8_t cond_order_step(uint8_t c, bool forward) {
  for (uint8_t n = 0; n < 5; n++) {
    if (kCondJoins[n][!forward] == c) {
      return kCondJoins[n][forward];
    }
  }
  if (forward) {
    return c < SEQ_COND_ITER_MAX ? (uint8_t)(c + 1) : c;
  }
  return c > SEQ_COND_100PCT ? (uint8_t)(c - 1) : c;
}

namespace {

constexpr uint8_t kStepPageVisibleSteps = 16;
constexpr uint8_t kStepPageKeyboardKeys = 24;

uint8_t page_step_offset() {
  return SeqPage::page_select * kStepPageVisibleSteps;
}

SeqStepTrackRef step_track_for(uint8_t track) NOINLINE();
SeqStepTrackRef step_track_for(uint8_t track) {
  return seq_step_track_for(track);
}

SeqStepTrackRef active_step_track() NOINLINE();
SeqStepTrackRef active_step_track() { return seq_step_active_track(); }

#ifdef MCL_HAS_EXTENDED_PANEL_INPUT
void retain_shift_step_selection(SeqStepPage &page, uint8_t track) {
  bitfield_set(&page.shift_select_latch, track);
  bitfield_set(&note_interface.notes_on, track);
  bitfield_clear(&note_interface.notes_off, track);
}

void clear_shift_step_selection(SeqStepPage &page) {
  uint16_t latch = page.shift_select_latch;
  if (latch == 0) {
    return;
  }
  for (uint8_t n = 0; n < kStepPageVisibleSteps; ++n) {
    if (bitfield_test(&latch, n)) {
      note_interface.clear_note(n);
    }
  }
  page.shift_select_latch = 0;
}
#endif

bool send_step_leds(SeqStepTrackRef active_track, uint16_t mask) {
  if (mask == trigled_mask) {
    return false;
  }
  trigled_mask = mask;
  active_track.set_step_edit_trig_leds(mask, TRIGLED_STEPEDIT);
  return true;
}

// Publish the edited page without waiting for the next OLED frame. Read the
// whole mask because a track or page change may precede that frame too.
void send_pattern_edit(SeqStepPage &page, SeqStepTrackRef active_track) {
  if (SeqPage::mask_type != MASK_PATTERN) {
    return;
  }
  uint64_t mask = 0;
  active_track.get_mask(&mask, MASK_PATTERN);
  page.shed_mask(mask, active_track.length(), page_step_offset());
  send_step_leds(active_track, mask);
}

void draw_active_step_masks(SeqStepPage &page, SeqStepTrackRef active_track,
                            uint8_t offset,
                            bool show_current_step = true) NOINLINE();
void draw_active_step_masks(SeqStepPage &page, SeqStepTrackRef active_track,
                            uint8_t offset, bool show_current_step) {
  uint64_t mask = 0, mute_mask = 0, slide_mask = 0;
  uint64_t led_mask = 0;
  uint64_t display_mask = 0;
  uint8_t step_count = active_track.step_count();
  uint8_t length = active_track.length();

  active_track.get_mask(&mask, MASK_PATTERN);
  display_mask = mask;
  switch (SeqPage::mask_type) {
  case MASK_PATTERN:
    led_mask = mask;
    mute_mask = active_track.mute_mask();
    break;
  case MASK_MUTE:
    mute_mask = active_track.mute_mask();
    led_mask = mute_mask;
    break;
  case MASK_SLIDE:
    active_track.get_mask(&slide_mask, MASK_SLIDE);
    led_mask = slide_mask;
    break;
  case MASK_SWING:
    display_mask = 0;
    active_track.get_mask(&slide_mask, MASK_SWING);
    led_mask = slide_mask;
    break;
  }

  uint64_t locks_on_step_display_mask = 0;
  active_track.get_mask(&locks_on_step_display_mask, MASK_LOCKS_ON_STEP);
  page.shed_mask(locks_on_step_display_mask, length, 0);
  page.draw_lock_mask(offset, locks_on_step_display_mask, step_count, length,
                      show_current_step);

  page.shed_mask(led_mask, length, offset);
  page.draw_mask(offset, display_mask, step_count, length, mute_mask,
                 slide_mask);

  if (SeqPage::recording) {
    return;
  }

  uint64_t locks_on_step_mask_ = locks_on_step_display_mask;
  page.shed_mask(locks_on_step_mask_, length, offset);

  if (send_step_leds(active_track, led_mask)) {
    if (active_track.uses_kit_sound() && SeqPage::mask_type == MASK_MUTE) {
      active_track.set_step_edit_trig_leds(mask, TRIGLED_STEPEDIT, 1);
    }
    if (SeqPage::mask_type == MASK_MUTE) {
      GUI_hardware.led.set_trigleds(mask, TRIGLED_STEPEDIT, 1);
    }
  }
  if ((uint16_t)locks_on_step_mask_ != locks_on_step_mask) {
    locks_on_step_mask = locks_on_step_mask_;
    active_track.set_step_edit_trig_leds(locks_on_step_mask, TRIGLED_STEPEDIT,
                                         1);
  }

  GUI_hardware.led.set_trigleds(led_mask, TRIGLED_STEPEDIT);
  GUI_hardware.led.set_trigleds(locks_on_step_mask, TRIGLED_STEPEDIT, 1);
  if (MidiClock.state == 2 && step_count >= offset &&
      step_count < offset + kStepPageVisibleSteps) {
    GUI_hardware.led.toggle_trigled(step_count - offset);
  }
}

// Open or redraw the microtiming popup on the device. A Machinedrum that
// shows conditions there is sent the step's condition and mode with it, in
// its own condition numbers.
void notify_remote_microtiming(SeqStepTrackRef active_track,
                               uint8_t encoder_value, uint8_t step) NOINLINE();
void notify_remote_microtiming(SeqStepTrackRef active_track,
                               uint8_t encoder_value, uint8_t step) {
  uint8_t condition = MICROTIMING_NO_CONDITION;
  uint8_t mode = 0;
  if (step != 255 && active_track.uses_kit_sound() &&
      MD.microtimingCondition()) {
    condition = seq_cond_to_md(active_track.conditional_id(step));
    mode = active_track.condition_mode(step);
  }
  active_track.draw_microtiming(encoder_value, condition, mode);
}

// step is the held step whose popup the device should show, or 255 to draw
// on MCL's own display only.
void draw_active_microtiming(SeqStepTrackRef active_track, uint8_t encoder_value,
                             bool notify_remote, uint8_t step = 255) NOINLINE();
void draw_active_microtiming(SeqStepTrackRef active_track, uint8_t encoder_value,
                             bool notify_remote, uint8_t step) {
  // The popup shows the condition as the COND knob prints it.
  char condition[5];
  seq_step_page.conditional_str(condition, seq_param1.getValue());
#if !defined(__AVR__)
  if (active_track.uses_signed_microtiming()) {
    mcl_gui.draw_microtiming_spsx(
        active_track.timing_ruler_speed(),
        active_track.microtiming_from_encoder(encoder_value), condition);
    if (notify_remote) {
      notify_remote_microtiming(active_track, encoder_value, step);
    }
    return;
  }
#endif
  mcl_gui.draw_microtiming(active_track.speed(), encoder_value, condition);
  if (notify_remote) {
    notify_remote_microtiming(active_track, encoder_value, step);
  }
}

} // namespace

bool SeqStepPage::close_mask_mode() {
  if (mask_type == MASK_PATTERN) {
    return false;
  }
  mask_type = MASK_PATTERN;
  if (return_to_grid_on_mask_close) {
    return_to_grid_on_mask_close = false;
    mcl.setPage(GRID_PAGE);
  } else {
    config_mask_info(false);
  }
  return true;
}

bool SeqStepPage::toggle_mask(uint8_t mask, bool func_down) {
  if (func_down) {
    if (mask == MASK_LOCK) {
      mask = MASK_SWING;
    }
    if (mask_type == MASK_LOCK) {
      mask_type = MASK_SWING;
    }
    if (mask_type == mask) {
      suppress_mask_shortcut_mask = mask;
      close_mask_mode();
    } else {
      mask_type = mask;
      config_mask_info(false);
    }
    return true;
  }
  return false;
}

bool SeqStepPage::should_suppress_mask_shortcut(uint8_t mask) {
  return suppress_mask_shortcut_mask == mask;
}

void SeqStepPage::clear_mask_shortcut_suppress() {
  suppress_mask_shortcut_mask = 255;
}

void SeqStepPage::config() {
  SeqStepTrackRef active_track = active_step_track();

  uint8_t driver_pitch_max = 0;
  bool is_midi_model = false;
  if (active_track.configure_panel(info1, sizeof(info1), driver_pitch_max,
                                   is_midi_model)) {
    SeqPage::is_midi_model = is_midi_model;
    seq_param4.max = driver_pitch_max;
    seq_param4.cur = 0;
    seq_param4.old = 0;
    config_mask_info(mask_type == MASK_PATTERN);
    config_encoders();
    config_as_trackedit();
    return;
  }
}

void SeqStepPage::config_encoders() {
  if (show_seq_menu) {
    return;
  }

  SeqStepTrackRef active_track = active_step_track();
  uint8_t condition_count = active_track.condition_count();
  seq_param1.max = condition_count * 2;
  seq_param1.cur = condition_count;
  seq_param1.old = seq_param1.cur;
  seq_param3.cur = active_track.length();
  seq_param3.old = seq_param3.cur;
  seq_param2.cur = active_track.timing_encoder_center();
  seq_param2.old = seq_param2.cur;
  seq_param2.min = active_track.timing_encoder_min();
  seq_param2.max = active_track.timing_encoder_max();
}

void SeqStepPage::init() {
  DEBUG_PRINT_FN();
  DEBUG_PRINTLN(F("init seqstep"));
  SeqPage::init();

  pitch_param = 255;
  SeqPage::select_device_idx(DeviceIdx::Primary);
  SeqStepTrackRef active_track = active_step_track();

  seq_menu_page.menu.enable_entry(SEQ_MENU_MASK, true);
  seq_menu_page.menu.enable_entry(SEQ_MENU_SOUND,
                                  active_track.uses_kit_sound());
  seq_menu_page.menu.enable_entry(SEQ_MENU_LENGTH_PRIMARY, true);
  seq_menu_page.menu.enable_entry(SEQ_MENU_SWING, true);

  midi_events.setup_callbacks();
  key_interface.on();
  active_track.set_step_edit_rec_mode(1);
  key_interface.send_trig_leds(TRIGLED_STEPEDIT);
  check_and_set_page_select();

  active_track.sync_step_edit();

  trigled_mask = 0;
  locks_on_step_mask = 0;
  config();

  reset_on_release = false;
  ignore_release = 0;
#ifdef MCL_HAS_EXTENDED_PANEL_INPUT
  clear_shift_step_selection(*this);
#endif
  update_params_queue = false;
  ((MCLEncoder *)encoders[2])->handler = pattern_len_handler;
  seq_param1.max = active_track.condition_count() * 2;
  seq_param2.min = active_track.timing_encoder_min();
  seq_param2.old = active_track.timing_encoder_center();
  seq_param1.cur = active_track.condition_count();
  seq_param1.old = seq_param1.cur;
  seq_param3.max = 64;
  seq_param3.min = 1;
}

void SeqStepPage::disable_paramupdate_events() {
  SeqStepTrackRef active_track = active_step_track();
  if (!active_track.uses_kit_sound()) {
    return;
  }
  active_track.set_live_param_update(false);
}

void SeqStepPage::enable_paramupdate_events() {
  SeqStepTrackRef active_track = active_step_track();
  if (!active_track.uses_kit_sound()) {
    return;
  }
  active_track.set_live_param_update(true);
}

void SeqStepPage::cleanup() {
  SeqStepTrackRef active_track = active_step_track();
  midi_events.remove_callbacks();
  return_to_grid_on_mask_close = false;
#ifdef MCL_HAS_EXTENDED_PANEL_INPUT
  clear_shift_step_selection(*this);
#endif
  enable_paramupdate_events();
  SeqPage::cleanup();
  params_reset();
  if (active_track.uses_kit_sound()) {
    active_track.set_step_edit_rec_mode(0);
    active_track.clear_step_edit_popup();
    active_track.end_param_editor();
  }
}

void SeqStepPage::display() {
  SeqStepTrackRef active_track = active_step_track();

  oled_display.clearDisplay();
  draw_knob_frame();

  uint8_t timing_center = active_track.timing_display_center();

  draw_knob_conditional(seq_param1.getValue());
  draw_knob_timing(seq_param2.getValue(), timing_center);

  char K[5];
  mcl_gui.put_value_at(seq_param3.getValue(), K);
  if (ptc_groups.track_has_group(seq_primary_track_index())) {
    draw_knob(2, mclstr_plen, K);
  } else {
    draw_knob(2, mclstr_len, K);
  }
  bool is_ptc = active_track.uses_note_pitch();
  if (show_pitch && is_ptc) {
    mclstr_init_dash(K);
    if (seq_param4.cur != 0) {
      // An X.20 Machinedrum labels tonal notes itself (C3 = 60): show its
      // octave, two below this label's numbering, -1 at the lowest.
      const uint8_t mdx_note = active_track.uses_kit_sound()
          ? MD.mdxTonalNote(seq_primary_track_index(), seq_param4.cur) : 0;
      if (mdx_note >= 24) {
        seq_copy_note_label(mdx_note - 24, K);
      } else if (mdx_note) {
        seq_copy_note_label(mdx_note - 12, K);
        K[2] = '-';
        K[3] = '1';
        K[4] = '\0';
      } else {
        seq_copy_note_label(seq_param4.cur, K);
      }
    }
    draw_knob(3, mclstr_ptc, K);
  }

  if (mask_type == MASK_PATTERN &&
      mcl_gui.show_encoder_value(&seq_param4) && (seq_param4.cur > 0) &&
      (note_interface.notes_count_on() > 0) && (!show_seq_menu) && (is_ptc) &&
      !(recording)) {
    uint64_t note_mask[2] = {};
    uint8_t note = seq_param4.cur; // + tuning->base;
    bitfield_set(&note_mask, note);
    mcl_gui.draw_keyboard(32, 23, 6, 9, kStepPageKeyboardKeys, note_mask);
    SeqPage::display();
  }

  else {
    uint8_t _midi_lock_tmp = MidiUartParent::handle_midi_lock;
    MidiUartParent::handle_midi_lock = 1;

    draw_active_step_masks(*this, active_track, page_step_offset());

    MidiUartParent::handle_midi_lock = _midi_lock_tmp;

    SeqPage::display();
    // An X.20 Machinedrum keeps its popup open while the trig is held, also
    // when UP/DOWN/LEV only change the condition; MCL's ruler stays with it.
    // Older firmware: the ruler shows while the timing knob counts as used.
    if (microtiming_overlay_active() &&
        ((MD.microtimingCondition() && active_track.uses_kit_sound()) ||
         mcl_gui.show_encoder_value(&seq_param2)) &&
        (note_interface.notes_count_on() > 0) && (!show_seq_menu) &&
        (!recording)) {
      draw_active_microtiming(active_track, seq_param2.cur, false);
    }
  }
  if (prepare) {
    page_select_page.prepare_overlay();
    prepare = false;
  }
  // The SPS bottom-32 strip is now an overlay (SpsStripPage) installed
  // by SpsMode while the latch is active; rendering happens via the
  // GUI overlay slot, not from inside this page's display().
}

void SeqStepPage::loop() {
  SeqStepTrackRef active_track = active_step_track();
  if (!active_track.step_editor_available()) {
    mcl.setPage(GRID_PAGE);
    return;
  }
  SeqPage::loop();

  if (recording)
    return;

  uint8_t _midi_lock_tmp = MidiUartParent::handle_midi_lock;
  MidiUartParent::handle_midi_lock = 1;
  if (pitch_param != 255) {
    seq_param4.cur = pitch_param;
    pitch_param = 255;
  }

  bool seq_param1_changed = seq_param1.hasChanged();
  bool seq_param2_changed = seq_param2.hasChanged();
  bool seq_param4_changed = seq_param4.hasChanged();
  if (seq_param1_changed || seq_param2_changed || seq_param4_changed) {
    bool has_note_pitch = active_track.uses_note_pitch();
    bool has_kit_sound = active_track.uses_kit_sound();

    for (uint8_t n = 0; n < kStepPageVisibleSteps; n++) {
      if (note_interface.is_note_on(n)) {
        uint8_t step = n + page_step_offset();
        if (step < active_track.length()) {
          bool cond_plock;
          uint8_t condition = active_track.step_conditional_from_knob(
              seq_param1.cur, &cond_plock);
          // "No condition" is one knob position: the step keeps its own
          // mode there, for the condition chosen next.
          if (condition == 0) {
            cond_plock = active_track.conditional_plock(step);
          }

          if (seq_param1_changed || seq_param2_changed) {
            active_track.clear_step_oneshot(step);
          }
          active_track.set_conditional(step, condition, cond_plock);
          active_track.set_timing_from_encoder(step, seq_param2.cur);

          // A Machinedrum that shows the condition on its microtiming
          // popup gets it there; an older one gets the short popup text.
          const bool popup_condition =
              has_kit_sound && MD.microtimingCondition();
          if (seq_param2_changed) {
            set_microtiming_overlay_active(true);
            draw_active_microtiming(active_track, seq_param2.cur, true, step);
          } else if (seq_param1_changed && popup_condition) {
            set_microtiming_overlay_active(true);
            notify_remote_microtiming(active_track, seq_param2.cur, step);
          }
          if (seq_param1_changed && has_kit_sound && !popup_condition) {
            char str[5];
            if (condition > 0) {
              conditional_str(str, seq_param1.getValue(), true);
              active_track.popup_text(str);
            }
          }
          switch (mask_type) {
          case MASK_PATTERN:
            active_track.set_step(step, MASK_PATTERN, true);
            break;
          }
          if (has_note_pitch && seq_param4_changed && seq_param4.cur > 0) {
            uint8_t pitch = active_track.pitch_lock_from_note(seq_param4.cur);
            if (pitch != 255) {
              active_track.set_track_pitch(step, pitch);
            }
            seq_step_page.encoders_used_clock[3] = read_clock_ms();
          }
        }
      }
    }
    seq_param1.old = seq_param1.cur;
    seq_param2.old = seq_param2.cur;
    seq_param4.old = seq_param4.cur;
  }

  if (update_params_queue &&
      clock_diff(update_params_clock, read_clock_ms()) > 400) {
    enable_paramupdate_events();
    update_params_queue = false;
  }

  if (note_interface.trig_notes_all_released() && !grid_page.bank_popup) {
    config_encoders();
    init_encoders_used_clock();
    active_track.end_param_editor();

    update_params_queue = true;
    update_params_clock = read_clock_ms();

    note_interface.init_notes();
  }
  MidiUartParent::handle_midi_lock = _midi_lock_tmp;
}

void SeqStepPage::send_locks(uint8_t step) {
  SeqStepTrackRef active_track = active_step_track();
  if (!active_track.uses_kit_sound()) {
    return;
  }
  uint8_t params[SPS_PARAMS_PER_TRACK];
  memset(params, 255, sizeof(params));
  active_track.get_step_locks(step, params, true);
  active_track.begin_param_editor(params, sizeof(params));
}

void SeqStepPage::disable_microtiming_overlay() {
  if (microtiming_overlay_active()) {
    active_step_track().close_microtiming();
    set_microtiming_overlay_active(false);
  }
}

bool SeqStepPage::handleEvent(gui_event_t *event) {

  if (EVENT_CMD(event) && event->source == MDX_KEY_FUNC &&
      event->mask == EVENT_BUTTON_RELEASED) {
    clear_mask_shortcut_suppress();
  }

#ifdef MCL_HAS_EXTENDED_PANEL_INPUT
  if (EVENT_CMD(event) && event->source == MDX_KEY_FUNC &&
      event->mask == EVENT_BUTTON_RELEASED && shift_select_latch != 0) {
    clear_shift_step_selection(*this);
    disable_microtiming_overlay();
    show_pitch = false;
    return true;
  }
#endif

  if (SeqPage::handleEvent(event)) {
    return true;
  }

  if (EVENT_NOTE(event) && !grid_page.bank_popup) {
    SeqStepTrackRef active_track = active_step_track();
    uint8_t event_mask = event->mask;
    uint8_t port = event->port;
    uint8_t track = event->source;
    if (!seq_step_tracks_supports_trig_port(port)) {
      return true;
    }
    if (show_seq_menu) {
      opt_trackid = track + 1;
      note_interface.ignoreNextEvent(track);
      if (active_track.selects_track_locally()) {
        seq_set_primary_track_index(track);
        config();
      } else {
        select_track(seq_step_tracks_device_for_port(port), track);
      }
      seq_menu_page.select_item(0);
      return true;
    }
    uint8_t step = track + page_step_offset();
    uint8_t length = active_track.length();

    step_select = track;

    if (recording) {
      if (event_mask == EVENT_BUTTON_PRESSED) {
        reset_undo();
        config_encoders();
        seq_step_tracks_trigger(port, track, 127);
        last_rec_event = REC_EVENT_TRIG;
        last_step = track;

        if (MidiClock.state == 2) {
          step_track_for(track).record_track(127);
        }
        key_interface.send_trig_leds(TRIGLED_OVERLAY);
        return true;
      }
      if (event_mask == EVENT_BUTTON_RELEASED) {
        key_interface.send_trig_leds(TRIGLED_OVERLAY);
        return true;
      }
    }

    if (event_mask == EVENT_BUTTON_PRESSED) {
      update_params_queue = false;
      disable_paramupdate_events();

      if (step >= length) {
        return true;
      }

      send_locks(step);
      show_pitch = (mask_type == MASK_PATTERN) && active_track.uses_step_pitch();

      // Cond
      uint8_t condition = active_track.knob_conditional_from_step(
          active_track.conditional_id(step),
          active_track.conditional_plock(step));
      seq_param1.cur = condition;
      seq_param1.old = seq_param1.cur;

      if (active_track.uses_note_pitch()) {
        uint8_t pitch_param = active_track.pitch_lock_param_id();
        uint8_t pitch = active_track.get_track_lock_implicit(step, pitch_param);
        if (pitch > 127) {
          pitch = active_track.default_pitch_lock();
        }
        uint8_t note_num = active_track.note_from_pitch_lock(pitch);
        seq_param4.cur = (note_num == 255) ? 0 : note_num;
      }
      seq_param4.old = seq_param4.cur;
      seq_param2.cur = active_track.timing_encoder_for_step(step);
      seq_param2.old = seq_param2.cur;
      seq_param2.min = active_track.timing_encoder_min();
      seq_param2.max = active_track.timing_encoder_max();
      // An X.20 Machinedrum's popup is open on another held step: bring it
      // to this one. Older firmware keeps its popup where it is.
      if (microtiming_overlay_active() && MD.microtimingCondition()) {
        notify_remote_microtiming(active_track, seq_param2.cur, step);
      }
      resetEncoderFocus();
      if (!active_track.get_step(step, mask_type)) {
        reset_undo();
        if (mask_type == MASK_PATTERN) {
          bool cond_plock;
          uint8_t step_condition =
              active_track.step_conditional_from_knob(condition, &cond_plock);
          active_track.clear_step_oneshot(step);
          active_track.set_conditional(step, step_condition, cond_plock);
          active_track.set_timing_from_encoder(step, seq_param2.cur);
          active_track.clear_mute(step);
        }
        active_track.set_step(step, mask_type, true);
        send_pattern_edit(*this, active_track);
        bitfield_set(&ignore_release, track);
      }
    } else if (event_mask == EVENT_BUTTON_RELEASED) {
#ifdef MCL_HAS_EXTENDED_PANEL_INPUT
      if (step < length && key_interface.is_key_down(MDX_KEY_FUNC)) {
        bitfield_clear(&ignore_release, track);
        retain_shift_step_selection(*this, track);
        return true;
      }
#endif
      disable_microtiming_overlay();
      show_pitch = false;
      if (bitfield_test(&ignore_release, track)) {
        bitfield_clear(&ignore_release, track);
        return true;
      }
      if (step >= length) {
        return true;
      }

      if (active_track.get_step(step, mask_type)) {
        if (clock_diff(note_interface.note_hold[port], read_clock_ms()) <
            TRIG_HOLD_TIME) {
          reset_undo();
          active_track.set_step(step, mask_type, false);
          send_pattern_edit(*this, active_track);
          if (mask_type == MASK_PATTERN) {
            active_track.clear_step_oneshot(step);
            active_track.clear_conditional(step);
            active_track.reset_timing(step);
            if (active_track.clears_mute_on_pattern_clear()) {
              active_track.clear_mute(step);
            }
          }
        }
      }
      return true;
    }
    return true;
  } // end EVENT_NOTE

  if (EVENT_CMD(event)) {
    SeqStepTrackRef active_track = active_step_track();
    uint8_t key = event->source;
    uint8_t event_mask = event->mask;
    uint8_t first_note = note_interface.get_first_trig_note();
    uint8_t page_offset = page_step_offset();
    uint8_t step = (first_note == 255) ? 255 : first_note + page_offset;

    switch (key) {
    // ENCODER BUTTONS
    case 0x10:
    case 0x11:
    case 0x12:
    case 0x13:
    case 0x14:
    case 0x15:
    case 0x16:
    case 0x17: {
      if (step == 255) {
        return true;
      }
      uint8_t param = 0;
      if (!active_track.param_from_key(key, &param)) {
        return true;
      }
      if (param >= active_track.lock_param_count()) {
        return true;
      }
      if (event_mask == EVENT_BUTTON_RELEASED) {
        for (uint8_t n = 0; n < kStepPageVisibleSteps; n++) {
          if (note_interface.is_note_on(n)) {
            active_track.clear_step_lock(n + page_offset, param);
          }
        }
      }
      if (event_mask == EVENT_BUTTON_PRESSED) {
        int8_t lock_idx = active_track.find_param(param);
        for (uint8_t n = 0; n < kStepPageVisibleSteps; n++) {
          if (note_interface.is_note_on(n)) {
            uint8_t s = n + page_offset;
            if (lock_idx == -1 || !active_track.step_has_lock(s, lock_idx)) {
              uint8_t value = active_track.current_lock_value(param);
              active_track.set_track_locks(s, param, value);
              key_interface.ignoreNextEvent(key);
            }
          }
        }
      }
      send_locks(step);
      return true;
    }
    }

    if (event_mask == EVENT_BUTTON_PRESSED) {
      const bool func_down = key_interface.event_func_down(event);
      switch (key) {
      case MDX_KEY_COPY: {
        // Note copy
        if (step != 255) {
          opt_copy_step_handler(255);
          disable_microtiming_overlay();
        } else if (key_interface.is_key_down(MDX_KEY_SCALE)) {
          opt_copy_page_handler_cb();
          page_copy = 1;
          key_interface.ignoreNextEvent(MDX_KEY_SCALE);
        } else {
          // Track copy
          opt_copy = recording ? 2 : 1;
          opt_copy_track_handler_cb();
        }
        return true;
      }
      case MDX_KEY_PASTE: {
        // Note paste
        reset_undo();
        if (step != 255) {
          opt_paste_step_handler();
          disable_microtiming_overlay();
          send_locks(step);
        } else if (key_interface.is_key_down(MDX_KEY_SCALE)) {
          if (!page_copy || (opt_undo != 255)) {
            break;
          }
          opt_paste_page_handler();
          key_interface.ignoreNextEvent(MDX_KEY_SCALE);
        } else {
          // Track paste
          opt_paste = recording ? 2 : 1;
          opt_paste_track_handler();
        }
        return true;
      }
      case MDX_KEY_CLEAR: {
        // Note clear
        if (step != 255) {
          if (last_step != step) {
            reset_undo();
          }
          opt_clear_step = 1;
          opt_clear_step_handler();
          disable_microtiming_overlay();
          last_step = step;
        } else if (key_interface.is_key_down(MDX_KEY_SCALE)) {
          page_copy = 1;
          opt_clear_page_handler();
          key_interface.ignoreNextEvent(MDX_KEY_SCALE);
        } else {
          // Track clear
          opt_clear = recording ? 2 : 1;
          opt_clear_track_handler();
        }
        return true;
      }
      case MDX_KEY_NO: {
        if (close_mask_mode()) {
          return true;
        }
        for (uint8_t n = 0; n < kStepPageVisibleSteps; n++) {
          if (note_interface.is_note_on(n)) {
            active_track.toggle_mute(n + page_offset);
          }
        }
        return true;
      }
      case MDX_KEY_MUTE:
        if (func_down) {
          return false;
        }
        // fallthrough: MUTE (released) behaves like BANKA
      case MDX_KEY_BANKA:
      case MDX_KEY_BANKB:
      case MDX_KEY_BANKC:
      case MDX_KEY_BANKD: {
        // BANKA/BANKB -> MUTE, BANKC -> SWING, BANKD -> SLIDE; MUTE -> MUTE.
        uint8_t bank_mask = MASK_MUTE;
        if (key != MDX_KEY_MUTE && key >= MDX_KEY_BANKC) {
          bank_mask = key - MDX_KEY_BANKA;
        }
        if (toggle_mask(bank_mask, func_down))
          return true;
        break;
      }
      }
      if (step != 255) {
        // As in an X.20 Machinedrum's own step edit, the first arrow press
        // with a step held opens its microtiming popup; later presses edit.
        if ((key == MDX_KEY_LEFT || key == MDX_KEY_RIGHT ||
             key == MDX_KEY_UP || key == MDX_KEY_DOWN) &&
            !microtiming_overlay_active() && active_track.uses_kit_sound() &&
            MD.microtimingCondition()) {
          set_microtiming_overlay_active(true);
          notify_remote_microtiming(active_track, seq_param2.cur, step);
          // MCL's own ruler shows while the timing knob counts as used.
          encoders_used_clock[1] = read_clock_ms();
          return true;
        }
        switch (key) {
        case MDX_KEY_YES: {
          active_track.preview_step(step);
          reset_on_release = true;
          return true;
        }

        case MDX_KEY_UP:
        case MDX_KEY_DOWN: {
          uint8_t num_cond = active_track.condition_count();
          if (MD.microtimingCondition()) {
            // On the Machinedrum's popup the arrows pick the condition only,
            // stopping at both ends; PAGE owns the mode. At "no condition"
            // the mode is the one the step keeps.
            bool plock;
            uint8_t cond =
                seq_cond_knob_to_step(seq_param1.cur, num_cond, &plock);
            if (seq_param1.cur == num_cond) {
              cond = 0;
              plock = active_track.conditional_plock(step);
            }
            // UP steps forward through the Octatrack's order, as on an X.20
            // Machinedrum's own popup; FUNC steps on to the next category:
            // the event conditions, the probabilities, the iterations.
            const bool forward = key == MDX_KEY_UP;
            do {
              cond = cond_order_step(cond, forward);
            } while (func_down && cond != SEQ_COND_100PCT &&
                     cond != SEQ_COND_FILL && cond != SEQ_COND_10PCT &&
                     cond != SEQ_COND_ITER_BASE && cond != SEQ_COND_ITER_MAX);
            seq_param1.cur =
                cond ? seq_cond_step_to_knob(cond, plock, num_cond) : num_cond;
            return true;
          }
          if (func_down) {
            if (seq_param1.cur != num_cond) {
              seq_param1.cur = num_cond * 2 - seq_param1.cur;
            }
          } else if (key == MDX_KEY_UP) {
            if (seq_param1.cur < num_cond * 2) {
              seq_param1.cur += 1;
            }
          } else if (seq_param1.cur > 0) {
            seq_param1.cur -= 1;
          }
          return true;
        }
        case MDX_KEY_PAGE: {
          // PAGE on the Machinedrum's microtiming popup steps the condition
          // mode of the held steps, and the popup shows the result.
          if (!MD.microtimingCondition()) {
            break;
          }
          for (uint8_t n = 0; n < kStepPageVisibleSteps; n++) {
            uint8_t held = n + page_offset;
            if (note_interface.is_note_on(n) && held < active_track.length()) {
              active_track.cycle_condition_mode(held);
            }
          }
          // The knob's side follows the mode's lock flag.
          seq_param1.cur = active_track.knob_conditional_from_step(
              active_track.conditional_id(step),
              active_track.conditional_plock(step));
          seq_param1.old = seq_param1.cur;
          set_microtiming_overlay_active(true);
          notify_remote_microtiming(active_track, seq_param2.cur, step);
          return true;
        }
        case MDX_KEY_LEFT: {
          if (seq_param2.cur > seq_param2.min) --seq_param2.cur;
          return true;
        }
        case MDX_KEY_RIGHT: {
          if (seq_param2.cur < seq_param2.max) ++seq_param2.cur;
          return true;
        }
        }
      }
    }
  }
  if (EVENT_BUTTON(event)) {
#ifndef MCL_HAS_EXTENDED_PANEL_INPUT
    if (EVENT_RELEASED(event, Buttons.BUTTON1)) {
      toggle_record();
      return true;
    }
#endif
  }
  return false;
}

void SeqStepMidiEvents::onControlChangeCallback_Midi(uint8_t *msg) {
  uint8_t channel = MIDI_VOICE_CHANNEL(msg[0]);
  uint8_t param = msg[1];
  uint8_t value = msg[2];
  uint8_t track;
  uint8_t track_param;

  if (!seq_step_tracks_parse_kit_cc(channel, param, &track, &track_param) ||
      track >= kStepPageVisibleSteps) {
    return;
  }

  SeqStepTrackRef event_track = seq_step_track_for(track);
  // Engine, not device: the recorder writes into the active engine's lock
  // storage. If the device sends a param outside the active engine's lock
  // surface, drop it because there is nowhere to store it.
  if (track_param >= event_track.lock_param_count()) {
    return;
  }

  if (SeqPage::recording) {
    seq_step_page.last_rec_event = REC_EVENT_CC;
    if (MidiClock.state != 2)
      return;
    seq_step_page.last_param_id = track_param;
    seq_step_page.config_encoders();
    event_track.record_track_locks(track_param, value);
    return;
  }

  SeqStepTrackRef active_track = active_step_track();
  uint8_t store_lock = 255;
  for (uint8_t i = 0; i < kStepPageVisibleSteps; i++) {
    if ((note_interface.is_note_on(i))) {
      uint8_t step = i + page_step_offset();
      if (step < active_track.length()) {
        if (active_track.set_track_locks(step, track_param, value)) {
          store_lock = 0;
          uint8_t key = 0;
          if (active_track.key_for_param(track_param, &key)) {
            key_interface.ignoreNextEvent(key);
          }
        } else {
          store_lock = 1;
        }

        if (seq_step_page.mask_type == MASK_PATTERN) {
          if (!active_track.get_step(step, MASK_PATTERN)) {
            active_track.clear_step_oneshot(step);
          }
          active_track.set_pattern_step_from_edit(step, seq_param1.cur,
                                                  seq_param2.cur);
        }
      }
    }
  }
  if (store_lock == 0 && active_track.shows_lock_value_popup()) {
    char str[5];
    mclstr_init_dash_dash_space(str);
    char str2[4];
    mclstr_init_dash_space(str2);
    active_track.copy_lock_param_label(track_param, str, sizeof(str));
    if (!active_track.lock_value_text(track_param, value, str2)) {
      mcl_gui.put_value_at(value, str2);
    }
    oled_display.textbox(str, str2);
  }
  if (store_lock == 1) {
    oled_display.textbox_P(mclstr_lock_params, mclstr_full);
    // seq_step_page.send_locks(step);
  }
}

void SeqStepMidiEvents::setup_callbacks() {
  if (state) {
    return;
  }
  if (!seq_step_tracks_parse_kit_cc_enabled()) {
    return;
  }

  MidiClass *midi = seq_step_tracks_midi();
  if (midi == nullptr) {
    return;
  }
  midi->addOnControlChangeCallback(
      this,
      (midi_callback_ptr_t)&SeqStepMidiEvents::onControlChangeCallback_Midi);
#if !defined(__AVR__)
  bound_midi = midi;
#endif
  state = true;
}

void SeqStepMidiEvents::remove_callbacks() {

  if (!state) {
    return;
  }
#if !defined(__AVR__)
  MidiClass *midi = bound_midi;
#else
  MidiClass *midi = seq_step_tracks_midi();
#endif
  if (midi == nullptr) {
    state = false;
#if !defined(__AVR__)
    bound_midi = nullptr;
#endif
    return;
  }
  midi->removeOnControlChangeCallback(
      this,
      (midi_callback_ptr_t)&SeqStepMidiEvents::onControlChangeCallback_Midi);
  state = false;
#if !defined(__AVR__)
  bound_midi = nullptr;
#endif
}
