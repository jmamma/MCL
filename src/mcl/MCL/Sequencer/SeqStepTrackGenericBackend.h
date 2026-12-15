#pragma once

#include "../Drivers/Generic/Sequencer/StepSeqDefines.h"
#include "../Drivers/Generic/Sequencer/StepSeqTrack.h"
#include "../Drivers/MD/MD.h"
#include "../Drivers/MD/Sequencer/MDSeqTrack.h"
#include "../Drivers/MidiDevice.h"
#include "Devices/DeviceManager.h"
#include "Devices/DeviceParamResolver.h"
#include "Sequencer/SeqDefines.h"
#include "Sequencer/SeqTrack.h"
#include "Sequencer/MCLSeq.h"
#include <stddef.h>
#include <stdint.h>
#include <string.h>

class SeqStepTrackGenericBackend {
public:
  explicit SeqStepTrackGenericBackend(MDSeqTrack &track,
                                      DeviceIdx device_idx = DeviceIdx::Primary)
      : kind_(KIND_MD), device_idx_(device_idx) {
    tracks_.md = &track;
  }

  explicit SeqStepTrackGenericBackend(StepSeqDataTrackBase &track,
                                      DeviceIdx device_idx = DeviceIdx::Primary)
      : kind_(KIND_STEPSEQ), device_idx_(device_idx) {
    tracks_.stepseq = &track;
  }

  bool relative_timing() const {
    return kind_ == KIND_STEPSEQ && tracks_.stepseq->relativeTiming();
  }
  uint8_t timing_ruler_speed() const {
    return relative_timing() ? STEPSEQ_SPEED_1X : speed();
  }
  bool uses_signed_microtiming() const { return kind_ == KIND_STEPSEQ; }
  bool clears_mute_on_pattern_clear() const { return kind_ == KIND_STEPSEQ; }
  bool shows_lock_value_popup() const { return kind_ == KIND_MD; }

  bool uses_kit_sound() const {
    return kind_ == KIND_MD ? true : !tracks_.stepseq->owns_sound_data();
  }
  bool selects_track_locally() const {
    return kind_ == KIND_STEPSEQ && tracks_.stepseq->owns_sound_data();
  }
  bool uses_step_pitch() const {
    return uses_kit_sound() ||
           DeviceParamResolver::target_for_idx(param_device_idx(), param_dest())
               .uses_step_pitch();
  }

  bool configure_panel(char *info, size_t info_len, uint8_t &pitch_encoder_max,
                       bool &is_midi_model) const {
    if (uses_kit_sound()) {
      return step_edit()->configure_kit_sound_panel(
          param_context(), param_target(), info, (uint8_t)info_len,
          &pitch_encoder_max, &is_midi_model);
    }
    pitch_encoder_max = uses_step_pitch() ? 127 : 1;
    is_midi_model = false;
    return DeviceParamResolver::target_for_idx(param_device_idx(), param_dest())
        .target_label(info, (uint8_t)info_len);
  }

  bool step_editor_available() const {
    return !uses_kit_sound() || step_edit()->available(param_context());
  }

  void set_step_edit_rec_mode(uint8_t mode) const {
    if (uses_kit_sound()) {
      step_edit()->set_rec_mode(param_context(), mode);
    }
  }

  void sync_step_edit() const {
    if (uses_kit_sound()) {
      step_edit()->sync_track(param_context(), length(), speed(),
                              step_count(), swing_amount());
    }
  }

  void sync_step_edit(uint8_t length, uint8_t speed, uint8_t step_count) const {
    if (uses_kit_sound()) {
      step_edit()->sync_track(param_context(), length, speed, step_count,
                              swing_amount());
    }
  }

  void set_step_edit_trig_leds(uint16_t mask, uint8_t mode,
                               uint8_t blink = 0) const {
    if (uses_kit_sound()) {
      step_edit()->set_trig_leds(param_context(), mask, mode, blink);
    }
  }

  void set_live_param_update(bool enabled) const;

  bool uses_note_pitch() const {
    return uses_kit_sound() ? step_edit()->kit_sound_uses_note_pitch(
                                  param_context(), param_target())
                            : uses_step_pitch();
  }
  uint8_t note_from_pitch_lock(uint8_t pitch) const {
    return uses_kit_sound() ? step_edit()->kit_sound_note_from_pitch(
                                  param_context(), param_target(), pitch)
                            : pitch;
  }
  uint8_t pitch_lock_from_note(uint8_t note, uint8_t fine_tune = 255) const {
    return uses_kit_sound()
               ? step_edit()->kit_sound_pitch_from_note(
                     param_context(), param_target(), note, fine_tune)
               : note;
  }
  uint8_t default_pitch_lock() const {
    return uses_kit_sound() ? step_edit()->kit_sound_default_pitch(
                                  param_context(), param_target())
                            : 0;
  }

  bool param_from_key(uint8_t key, uint8_t *param) const {
    return uses_kit_sound() &&
           step_edit()->param_from_key(param_context(), param_target(), key,
                                       param);
  }
  bool key_for_param(uint8_t param, uint8_t *key) const {
    return uses_kit_sound() &&
           step_edit()->key_for_param(param_context(), param_target(), param,
                                      key);
  }
  bool begin_param_editor(uint8_t *params, uint8_t count) const {
    return uses_kit_sound() &&
           step_edit()->begin_param_editor(param_context(), param_target(),
                                           params, count);
  }
  void end_param_editor() const {
    if (uses_kit_sound()) {
      step_edit()->end_param_editor(param_context());
    }
  }
  void close_microtiming() const {
    if (uses_kit_sound()) {
      step_edit()->close_microtiming(param_context());
    }
  }
  void draw_microtiming(uint8_t encoder_value,
                        uint8_t condition = MICROTIMING_NO_CONDITION,
                        uint8_t mode = 0) const {
    if (!uses_kit_sound()) {
      return;
    }
    if (uses_signed_microtiming()) {
      step_edit()->draw_microtiming_signed(
          param_context(), timing_ruler_speed(), microtiming_from_encoder(encoder_value),
          condition, mode);
    } else {
      step_edit()->draw_microtiming(param_context(), speed(), encoder_value,
                                    condition, mode);
    }
  }
  void clear_step_edit_popup() const {
    if (uses_kit_sound()) {
      step_edit()->clear_popup(param_context());
    }
  }
  void popup_text(char *text, uint8_t persistent = 0) const {
    if (uses_kit_sound()) {
      step_edit()->popup_text(param_context(), text, persistent);
    }
  }

  uint8_t lock_param_count() const {
    return DeviceParamResolver::target_for_idx(param_device_idx(), param_dest())
        .lock_param_count();
  }
  uint8_t lock_slot_count() const {
    return kind_ == KIND_MD ? NUM_LOCKS : tracks_.stepseq->lock_slot_count();
  }
  bool lock_param_info(uint8_t param_id, SeqStepLockParamInfo &info) const {
    return DeviceParamResolver::target_for_idx(param_device_idx(), param_dest())
        .lock_param_info(param_id, &info);
  }
  uint8_t current_lock_value(uint8_t param_id) const {
    uint8_t value = 0;
    DeviceParamResolver::target_for_idx(param_device_idx(), param_dest())
        .lock_current_value(param_id, &value);
    return value;
  }
  bool copy_lock_param_label(uint8_t param_id, char *dst,
                             size_t dst_len) const {
    return DeviceParamResolver::target_for_idx(param_device_idx(), param_dest())
        .lock_param_label(param_id, dst, (uint8_t)dst_len);
  }
  // Four bytes; false when the value shows as its plain number.
  bool lock_value_text(uint8_t param_id, uint8_t value, char *dst) const {
    return DeviceParamResolver::target_for_idx(param_device_idx(), param_dest())
        .value_text(param_id, value, dst);
  }

  uint8_t length() const {
    return kind_ == KIND_MD ? tracks_.md->length : tracks_.stepseq->length;
  }
  uint8_t speed() const {
    return kind_ == KIND_MD ? tracks_.md->speed : tracks_.stepseq->speed;
  }
  uint8_t swing_amount() const {
    return kind_ == KIND_MD ? tracks_.md->swing_amount
                            : tracks_.stepseq->swing_amount_value();
  }
  uint8_t step_count() const {
    return kind_ == KIND_MD ? tracks_.md->step_count
                            : tracks_.stepseq->step_count;
  }
  uint8_t track_index() const {
    return kind_ == KIND_MD ? tracks_.md->track_number
                            : tracks_.stepseq->track_number;
  }
  uint8_t mute_state() const {
    return kind_ == KIND_MD ? tracks_.md->mute_state
                            : tracks_.stepseq->mute_state;
  }
  void set_mute_state(uint8_t state) {
    if (kind_ == KIND_MD) {
      tracks_.md->mute_state = state;
    } else {
      tracks_.stepseq->mute_state = state;
    }
  }
  void set_length(uint8_t len, bool expand = false) {
    if (kind_ == KIND_MD) {
      tracks_.md->set_length(len, expand);
    } else {
      tracks_.stepseq->set_length(len, expand);
    }
  }
  bool request_speed_change(uint8_t new_speed);

  void set_swing_amount(uint8_t amount) {
    if (kind_ == KIND_MD) {
      tracks_.md->request_swing_amount_change(amount);
    } else {
      tracks_.stepseq->request_swing_amount_change(amount);
    }
  }

  uint8_t condition_count() const {
    return kind_ == KIND_MD ? NUM_TRIG_CONDITIONS
                            : STEPSEQ_NUM_TRIG_CONDITIONS - 1;
  }
  void condition_label(uint8_t condition, bool plock, bool marker,
                       char *out) const;
  uint8_t step_conditional_from_knob(uint8_t condition, bool *plock) const {
    return seq_cond_knob_to_step(condition, condition_count(), plock);
  }
  uint8_t knob_conditional_from_step(uint8_t condition, bool plock) const {
    return seq_cond_step_to_knob(condition, plock, condition_count());
  }

  // Keep the signed knob centered at 127. Each detent on the relative
  // ruler is one local subdivision, independent of the packed byte.
  uint8_t timing_encoder_min() const {
    return relative_timing() ? 127 - 23 : (kind_ == KIND_MD ? 1 : 0);
  }
  uint8_t timing_encoder_center() const {
    return kind_ == KIND_MD ? SeqTrack::get_ticks_per_step(tracks_.md->speed)
                            : 127;
  }
  uint8_t timing_encoder_max() const {
    if (relative_timing()) return 127 + 23;
    return kind_ == KIND_MD
               ? (uint8_t)(SeqTrack::get_ticks_per_step(tracks_.md->speed) * 2 - 1)
               : 254;
  }
  uint8_t timing_display_center() const {
    return kind_ == KIND_MD ? SeqTrack::get_ticks_per_step(tracks_.md->speed) : 0;
  }
  uint8_t timing_encoder_for_step(uint8_t step) const {
    if (kind_ == KIND_MD) {
      uint8_t ticks_per_step = SeqTrack::get_ticks_per_step(tracks_.md->speed);
      return (uint8_t)SeqTrack::microtiming_to_timing(
          tracks_.md->microtiming[step], ticks_per_step);
    }
    const int8_t mt = tracks_.stepseq->microtiming_value(step);
    return uint8_t(127 + (relative_timing() ? stepseq_microtiming_to_ticks(mt, 24) : mt));
  }
  int8_t microtiming_from_encoder(uint8_t encoder_value) const {
    const int8_t offset = int8_t(encoder_value - 127);
    return relative_timing() ? stepseq_ticks_to_microtiming(offset, 24) : offset;
  }
  int8_t microtiming_for_step(uint8_t step) const {
    return kind_ == KIND_MD ? 0 : tracks_.stepseq->microtiming_value(step);
  }

  void rotate_left() {
    if (kind_ == KIND_MD) {
      tracks_.md->rotate_left();
    } else {
      tracks_.stepseq->rotate_left();
    }
  }
  void rotate_right() {
    if (kind_ == KIND_MD) {
      tracks_.md->rotate_right();
    } else {
      tracks_.stepseq->rotate_right();
    }
  }
  void reverse() {
    if (kind_ == KIND_MD) {
      tracks_.md->reverse();
    } else {
      tracks_.stepseq->reverse();
    }
  }
  void transpose(int8_t offset) {
    if (kind_ == KIND_MD) {
      tracks_.md->transpose(offset);
    } else {
      tracks_.stepseq->transpose(offset);
    }
  }
  void rotate_mask(uint8_t ui_mask, bool right) {
    if (kind_ == KIND_MD) {
      tracks_.md->rotate_mask(ui_mask, right ? DIR_RIGHT : DIR_LEFT);
      return;
    }

    uint8_t len = length();
    if (len < 2) {
      return;
    }
    if (right) {
      bool wrap = get_step(len - 1, ui_mask);
      for (uint8_t s = len - 1; s > 0; --s) {
        set_step(s, ui_mask, get_step(s - 1, ui_mask));
      }
      set_step(0, ui_mask, wrap);
    } else {
      bool wrap = get_step(0, ui_mask);
      for (uint8_t s = 0; s < len - 1; ++s) {
        set_step(s, ui_mask, get_step(s + 1, ui_mask));
      }
      set_step(len - 1, ui_mask, wrap);
    }
  }
  void get_mask(uint64_t *mask, uint8_t ui_mask) const;
  bool get_step(uint8_t step, uint8_t ui_mask) const;
  void set_step(uint8_t step, uint8_t ui_mask, bool value);

  uint8_t conditional_id(uint8_t step) const {
    return kind_ == KIND_MD ? tracks_.md->steps[step].cond_id
                            : tracks_.stepseq->conditional_id_value(step);
  }
  bool conditional_plock(uint8_t step) const {
    return kind_ == KIND_MD ? tracks_.md->steps[step].cond_plock
                            : tracks_.stepseq->conditional_plock_value(step);
  }
  void set_conditional(uint8_t step, uint8_t condition, bool plock) {
    if (kind_ == KIND_MD) {
      auto &s = tracks_.md->steps[step];
      if (s.cond_id != condition || s.cond_plock != plock) {
        tracks_.md->clear_step_oneshot(step);
      }
      s.cond_id = condition;
      s.cond_plock = plock;
    } else {
      tracks_.stepseq->set_conditional_value(step, condition, plock);
    }
  }
  void clear_conditional(uint8_t step) { set_conditional(step, 0, false); }
  // The Machinedrum's mode number: 0 TRIG, 1 TRIG+LOCK, 5 LOCK.
  uint8_t condition_mode(uint8_t step) const {
    return kind_ == KIND_MD ? (tracks_.md->steps[step].cond_plock ? 1 : 0)
                            : tracks_.stepseq->condition_mode_value(step);
  }
  void cycle_condition_mode(uint8_t step) {
    if (kind_ == KIND_MD) {
      auto &s = tracks_.md->steps[step];
      s.cond_plock = !s.cond_plock;
      tracks_.md->clear_step_oneshot(step);
    } else {
      tracks_.stepseq->cycle_condition_mode_value(step);
    }
  }
  void set_timing_from_encoder(uint8_t step, uint8_t encoder_value) {
    if (kind_ == KIND_MD) {
      int8_t mt = SeqTrack::timing_to_microtiming(
          encoder_value, tracks_.md->get_ticks_per_step());
      if (tracks_.md->microtiming[step] != mt) {
        tracks_.md->clear_step_oneshot(step);
        tracks_.md->microtiming[step] = mt;
      }
    } else {
      int8_t mt = microtiming_from_encoder(encoder_value);
      if (tracks_.stepseq->microtiming_value(step) != mt) {
        tracks_.stepseq->clear_step_oneshot_state(step);
        tracks_.stepseq->set_microtiming_value(step, mt);
      }
    }
  }
  void set_pattern_step_from_edit(uint8_t step, uint8_t condition_knob,
                                  uint8_t timing_encoder);
  void reset_timing(uint8_t step) {
    if (kind_ == KIND_MD) {
      if (tracks_.md->microtiming[step] != 0) {
        tracks_.md->clear_step_oneshot(step);
        tracks_.md->microtiming[step] = 0;
      }
    } else {
      if (tracks_.stepseq->microtiming_value(step) != 0) {
        tracks_.stepseq->clear_step_oneshot_state(step);
        tracks_.stepseq->set_microtiming_value(step, 0);
      }
    }
  }
  void clear_step_oneshot(uint8_t step) {
    if (kind_ == KIND_MD) {
      tracks_.md->clear_step_oneshot(step);
    } else {
      tracks_.stepseq->clear_step_oneshot_state(step);
    }
  }
  void clear_mute(uint8_t step) {
    if (kind_ == KIND_MD) {
      tracks_.md->mute_mask &= ~(1ULL << step);
    } else {
      tracks_.stepseq->clear_step_mute(step);
    }
  }
  void toggle_mute(uint8_t step) {
    if (kind_ == KIND_MD) {
      tracks_.md->mute_mask ^= (1ULL << step);
    } else {
      tracks_.stepseq->toggle_step_mute(step);
    }
  }
  uint64_t mute_mask() const {
    return kind_ == KIND_MD ? tracks_.md->mute_mask
                            : tracks_.stepseq->mute_mask_value();
  }

  void enable_step_locks(uint8_t step) {
    if (kind_ == KIND_MD) {
      tracks_.md->enable_step_locks(step);
    } else {
      tracks_.stepseq->enable_step_locks(step);
    }
  }
  void clear_step_lock(uint8_t step, uint8_t param_id) {
    if (kind_ == KIND_MD) {
      tracks_.md->clear_step_lock(step, param_id);
    } else {
      tracks_.stepseq->clear_step_lock(step, param_id);
    }
  }
  void clear_step_locks(uint8_t step) {
    if (kind_ == KIND_MD) {
      tracks_.md->clear_step_locks(step);
    } else {
      tracks_.stepseq->clear_step_locks(step);
    }
  }
  void clear_param_locks(uint8_t param_id) {
    if (kind_ == KIND_MD) {
      tracks_.md->clear_param_locks(param_id);
    } else {
      tracks_.stepseq->clear_param_locks(param_id);
    }
  }
  void clear_locks() {
    if (kind_ == KIND_MD) {
      tracks_.md->clear_locks();
    } else {
      tracks_.stepseq->clear_locks();
    }
  }
  bool set_track_locks(uint8_t step, uint8_t param_id, uint8_t value) {
    return kind_ == KIND_MD
               ? tracks_.md->set_track_locks(step, param_id, value)
               : tracks_.stepseq->set_track_locks(step, param_id, value);
  }
  bool step_has_lock(uint8_t step, uint8_t lock_idx) const {
    return kind_ == KIND_MD ? tracks_.md->steps[step].is_lock(lock_idx)
                            : tracks_.stepseq->step_has_lock(step, lock_idx);
  }
  int8_t find_param(uint8_t param_id) const {
    uint8_t lock_idx = kind_ == KIND_MD
                           ? tracks_.md->find_param(param_id)
                           : tracks_.stepseq->find_param(param_id);
    return lock_idx == 255 ? -1 : (int8_t)lock_idx;
  }
  uint8_t pitch_lock_param_id() const {
    return DeviceParamResolver::target_for_idx(param_device_idx(), param_dest())
        .pitch_lock_param();
  }
  uint8_t get_track_lock_implicit(uint8_t step, uint8_t param_id) {
    return kind_ == KIND_MD
               ? tracks_.md->get_track_lock_implicit(step, param_id)
               : tracks_.stepseq->get_track_lock_implicit(step, param_id);
  }
  void clear_track(bool locks = true) {
    if (kind_ == KIND_MD) {
      tracks_.md->clear_track(locks);
    } else {
      tracks_.stepseq->clear_track(locks);
    }
  }
  void clear_step(uint8_t step);
  void clean_params() {
    if (kind_ == KIND_MD) {
      tracks_.md->clean_params();
    } else {
      tracks_.stepseq->clean_params();
    }
  }
  void copy_step(uint8_t step, MDSeqStep *md_step, StepSeqStep *stepseq_step) {
    if (kind_ == KIND_MD) {
      tracks_.md->copy_step(step, md_step);
    } else {
      tracks_.stepseq->copy_step(step, stepseq_step);
    }
  }
  void paste_step(uint8_t step, MDSeqStep *md_step,
                  StepSeqStep *stepseq_step) {
    if (kind_ == KIND_MD) {
      tracks_.md->paste_step(step, md_step);
    } else {
      tracks_.stepseq->paste_step(step, stepseq_step);
    }
  }
  void set_track_pitch(uint8_t step, uint8_t pitch) {
    if (kind_ == KIND_MD) {
      tracks_.md->set_track_pitch(step, pitch);
    } else {
      tracks_.stepseq->set_track_pitch(step, pitch);
    }
  }
  void get_step_locks(uint8_t step, uint8_t *params,
                      bool ignore_locks_disabled) {
    if (kind_ == KIND_MD) {
      tracks_.md->get_step_locks(step, params, ignore_locks_disabled);
    } else {
      tracks_.stepseq->get_step_locks(step, params, ignore_locks_disabled);
    }
  }
  void record_track(uint8_t velocity) {
    if (kind_ == KIND_MD) {
      tracks_.md->record_track(velocity);
    } else {
      tracks_.stepseq->record_track(velocity);
      mark_stepseq_host_dirty();
    }
  }
  void record_track_locks(uint8_t param_id, uint8_t value) {
    if (kind_ == KIND_MD) {
      tracks_.md->record_track_locks(param_id, value);
    } else {
      tracks_.stepseq->record_track_locks(param_id, value);
      mark_stepseq_host_dirty();
    }
  }
  bool preview_step(uint8_t step);

private:
  void mark_stepseq_host_dirty() const {
#if !defined(__AVR__)
    if (kind_ != KIND_STEPSEQ || device_idx_ != DeviceIdx::Primary ||
        !mcl_seq.using_spsx_tracks || tracks_.stepseq == nullptr) {
      return;
    }
    uint8_t track = tracks_.stepseq->track_number;
    if (track < NUM_MD_TRACKS) {
      MDSeqTrack::gui_update |= (uint16_t)(1u << track);
    }
#endif
  }

  DeviceIdx param_device_idx() const { return device_idx_; }
  uint8_t param_dest() const { return track_index() + 1; }
  DeviceContext param_context() const {
    return device_manager.context_for_device(param_device_idx());
  }
  uint8_t param_target() const { return track_index(); }
  DeviceStepEditCapability *step_edit() const {
    return param_context().device()->step_edit();
  }

  enum Kind : uint8_t { KIND_MD, KIND_STEPSEQ };
  union {
    MDSeqTrack *md;
    StepSeqDataTrackBase *stepseq;
  } tracks_;
  Kind kind_;
  DeviceIdx device_idx_;
};
