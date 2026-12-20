#ifndef STEP_SEQ_TRACK_H__
#define STEP_SEQ_TRACK_H__

#if !defined(__AVR__)

#include "StepSeqDefines.h"
#include "StepSeqTrackData.h"
#include "MidiUart.h"
#include "Sequencer/SeqTrack.h"
#include "Sequencer/SeqCondition.h"

class MCLSeq;

// ============================================================================
// StepSeqSlideData - Fixed-point slide interpolation (8.8 format)
// ============================================================================

class StepSeqSlideData {
public:
    int32_t x0;
    int32_t x1;
    uint16_t accum;
    uint16_t delta;
    int8_t y0;
    int8_t y1;

    void init() {
        x0 = 0;
        x1 = 0;
        accum = 0;
        delta = 0;
    }
};

// ============================================================================
// StepSeqTrack - Generic SPS-style step sequencer timing core
// ============================================================================

class StepSeqTrack : public SeqTrack {
public:
    // Set per seq call by the concrete backend.
    MidiUartClass *port = nullptr;
    MidiUartClass *port2 = nullptr;

    uint16_t tick_counter;

    StepSeqTrack() : SeqTrack() {
        active = 0;
        record_mutes = false;
        length = 16;
        speed = STEPSEQ_SPEED_1X;
        step_count = 0;
        tick_counter = 0;
        count_down = 0;
        cache_loaded = true;
        load_sound = false;
    }

    void step_count_inc() {
        if (step_count == length - 1) {
            step_count = 0;
        } else {
            step_count++;
        }
    }

    void update_legacy_progress_counter(uint16_t tps) {
        uint8_t legacy_tps = SeqTrack::get_speed_multiplier_int(speed);
        mod12_counter = (tps == 0)
                            ? 0
                            : (uint8_t)(((uint32_t)tick_counter * legacy_tps) / tps);
    }

    void seq() {
        uint16_t tps = get_ticks_per_step();
        tick_counter++;
        if (count_down) {
            count_down--;
            if (count_down == 0) {
                reset();
            }
        }
        if (tick_counter >= tps) {
            count_down = 0;
            tick_counter = 0;
            step_count_inc();
        }
        update_legacy_progress_counter(tps);
    }

    void reset() {
        tick_counter = 0;
        mod12_counter = 0;
        step_count = 0;
        count_down = 0;
        cache_loaded = true;
        load_sound = false;
    }

    void toggle_mute() { mute_state = !mute_state; }

    uint16_t get_ticks_per_step(uint8_t speed_);
    uint16_t get_ticks_per_step() { return get_ticks_per_step(speed); }

    uint16_t get_ticks_per_step_inline() {
        uint16_t tps;
        switch (speed) {
        default:
        case STEPSEQ_SPEED_1X:   tps = STEPSEQ_TICKS_PER_STEP_1X; break;
        case STEPSEQ_SPEED_2X:   tps = STEPSEQ_TICKS_PER_STEP_1X / 2; break;
        case STEPSEQ_SPEED_4X:   tps = STEPSEQ_TICKS_PER_STEP_1X / 4; break;
        case STEPSEQ_SPEED_3_4X: tps = STEPSEQ_TICKS_PER_STEP_1X * 4 / 3; break;
        case STEPSEQ_SPEED_3_2X: tps = STEPSEQ_TICKS_PER_STEP_1X * 2 / 3; break;
        case STEPSEQ_SPEED_1_2X: tps = STEPSEQ_TICKS_PER_STEP_1X * 2; break;
        case STEPSEQ_SPEED_1_4X: tps = STEPSEQ_TICKS_PER_STEP_1X * 4; break;
        case STEPSEQ_SPEED_1_8X: tps = STEPSEQ_TICKS_PER_STEP_1X * 8; break;
        }
        return tps;
    }

    uint8_t get_quantized_step(int8_t &microtiming_out, uint8_t quant = 255, bool relative = false);
};

// ============================================================================
// StepSeqTrackCond - Generic conditional trigger state
// ============================================================================

class StepSeqTrackCond : public StepSeqTrack {
public:
    uint8_t iterations[7];
    uint16_t cur_event_idx;
    uint8_t ignore_step;

    uint8_t conditional_flags;

    enum {
        CONDITIONAL_FIRST_RUN = SEQ_CONDITIONAL_FIRST_RUN,
        CONDITIONAL_PREV_TRIG = SEQ_CONDITIONAL_PREV_TRIG,
    };

    // Shared sequencer state for fill and neighbor trigger conditions.
    MCLSeq* seq_class = nullptr;

    StepSeqTrackCond() : StepSeqTrack() {
        reset();
    }

    void reset() {
        cur_event_idx = 0;
        seq_condition_reset(iterations, conditional_flags);
        StepSeqTrack::reset();
        ignore_step = 255;
    }

    void seq() {
        uint16_t tps = get_ticks_per_step();
        tick_counter++;
        if (count_down) {
            count_down--;
            if (count_down == 0) {
                reset();
            }
        }
        if (tick_counter >= tps) {
            count_down = 0;
            tick_counter = 0;
            step_count_inc();
        }
        update_legacy_progress_counter(tps);
    }

    void step_count_inc() {
        if (step_count == length - 1) {
            step_count = 0;
            cur_event_idx = 0;
            seq_condition_advance_cycle(iterations, conditional_flags);
        } else {
            step_count++;
        }
    }

    uint8_t get_iteration(uint8_t y) const {
        return seq_condition_get_iteration(iterations, y);
    }

    bool first_run() const {
        return seq_condition_first_run(conditional_flags);
    }

    void set_first_run(bool value) {
        seq_condition_set_first_run(conditional_flags, value);
    }

    virtual void set_length(uint8_t len, bool expand = false) = 0;
    virtual void clear_track(bool locks = true) = 0;
    virtual void rotate_left() = 0;
    virtual void rotate_right() = 0;
    virtual void reverse() = 0;
    virtual void transpose(int8_t offset) = 0;

    bool conditional(uint8_t condition);
    bool conditional(uint8_t condition, uint16_t fill_mask);
    void record_trig_result(bool fired);
    bool neighbor_fired() const;
};

// The UI/device layer stores either a generic 34-lock track or the hosted
// SPS-X specialization behind this non-owning runtime interface.
// Persistent fields stay in the lock-count-specialized data base below.
class StepSeqDataTrackBase : public StepSeqTrackCond {
public:
    virtual uint8_t lock_slot_count() const = 0;
    virtual bool relativeTiming() const { return false; }
    virtual uint8_t swing_amount_value() const = 0;
    virtual int8_t microtiming_value(uint8_t step) const = 0;
    virtual void set_microtiming_value(uint8_t step, int8_t value) = 0;
    virtual uint8_t conditional_id_value(uint8_t step) const = 0;
    virtual bool conditional_plock_value(uint8_t step) const = 0;
    virtual void set_conditional_value(uint8_t step, uint8_t condition,
                                       bool plock) = 0;
    // The Machinedrum's mode number: 0 TRIG, 1 TRIG+LOCK, 5 LOCK.
    virtual uint8_t condition_mode_value(uint8_t step) const = 0;
    // Step to the next mode, in the Machinedrum's order.
    virtual void cycle_condition_mode_value(uint8_t step) = 0;
    // Only a sequencer that plays LOCK offers it.
    virtual bool plays_lock_only() const { return false; }
    virtual uint64_t mute_mask_value() const = 0;
    virtual void clear_step_mute(uint8_t step) = 0;
    virtual void toggle_step_mute(uint8_t step) = 0;
    virtual bool step_has_lock(uint8_t step, uint8_t lock_idx) const = 0;

    virtual void get_mask(uint64_t* mask, uint8_t mask_type) const = 0;
    virtual bool get_step(uint8_t step, uint8_t mask_type) const = 0;
    virtual void set_step(uint8_t step, uint8_t mask_type, bool value) = 0;
    virtual void get_step_locks(uint8_t step, uint8_t* params,
                                bool include_all_locks = false) = 0;
    virtual void clear_step(uint8_t step) = 0;
    virtual void clear_step_locks(uint8_t step) = 0;
    virtual void enable_step_locks(uint8_t step) = 0;
    virtual void clear_step_lock(uint8_t step, uint8_t param_id) = 0;
    virtual void clear_param_locks(uint8_t param_id) = 0;
    virtual void clear_locks() = 0;
    virtual bool set_track_locks(uint8_t step, uint8_t track_param,
                                 uint8_t value) = 0;
    virtual uint8_t find_param(uint8_t param_id) const = 0;
    virtual uint8_t get_track_lock_implicit(uint8_t step,
                                            uint8_t param) = 0;
    virtual void clean_params() = 0;
    virtual void set_track_pitch(uint8_t step, uint8_t pitch) = 0;
    virtual void record_track(uint8_t velocity) = 0;
    virtual void record_track_locks(uint8_t track_param, uint8_t value) = 0;
    virtual void set_speed(uint8_t new_speed, uint8_t old_speed = 255,
                           bool timing_adjust = true) = 0;
    virtual void request_swing_amount_change(uint8_t amount) = 0;
    virtual void copy_step(uint8_t step, StepSeqStep* out) = 0;
    virtual void paste_step(uint8_t step, StepSeqStep* source,
                            const uint8_t* source_locks_params = nullptr) = 0;
    virtual void clear_step_oneshot_state(uint8_t step) = 0;
    virtual bool owns_sound_data() const = 0;
    virtual bool preview_step(uint8_t step) = 0;
};

// ============================================================================
// Lock-count-specialized parameter slide/glide state
// ============================================================================

template <std::size_t LockCount>
class BasicStepSeqSlideTrack : public StepSeqDataTrackBase {
public:
    StepSeqSlideData locks_slide_data[LockCount];
    uint8_t locks_slide_next_lock_val[LockCount];
    uint8_t locks_slide_next_lock_step[LockCount];
    uint8_t locks_slides_recalc = 255;
    uint16_t locks_slides_idx = 0;

    BasicStepSeqSlideTrack() : StepSeqDataTrackBase() {}

    void reset() {
        for (std::size_t n = 0; n < LockCount; ++n) {
            locks_slide_data[n].init();
        }
        StepSeqDataTrackBase::reset();
    }

    void prepare_slide(uint8_t lock_idx, int32_t x0, int32_t x1, int8_t y0,
                       int8_t y1);
    virtual void send_slides(volatile uint8_t *locks_params, uint8_t channel = 0);

protected:
    virtual void on_slide_dispatch_begin(uint8_t channel);
    virtual void dispatch_slide_value(uint8_t param, uint8_t value, uint8_t channel);
    virtual void on_slide_dispatch_end();
};

// ============================================================================
// Lock-count-specialized SPS-style step data operations
// ============================================================================

template <std::size_t LockCount>
class BasicStepSeqDataTrack
    : public BasicStepSeqTrackData<LockCount>,
      public BasicStepSeqSlideTrack<LockCount> {
public:
    using DataBase = BasicStepSeqTrackData<LockCount>;
    using SlideBase = BasicStepSeqSlideTrack<LockCount>;

    using DataBase::accent_mask;
    using DataBase::find_param;
    using DataBase::get_lockidx;
    using DataBase::locks;
    using DataBase::locks_params;
    using DataBase::microtiming;
    using DataBase::mute_mask;
    using DataBase::slide_mask;
    using DataBase::steps;
    using DataBase::swing_amount;
    using DataBase::relative_timing;
    bool relativeTiming() const override { return relative_timing; }
    using DataBase::swing_mask;
    using DataBase::track_length;
    using DataBase::track_speed;
    using DataBase::trig_mask;

    using SlideBase::cur_event_idx;
    using SlideBase::get_quantized_step;
    using SlideBase::get_ticks_per_step;
    using SlideBase::ignore_step;
    using SlideBase::length;
    using SlideBase::locks_slide_data;
    using SlideBase::locks_slide_next_lock_step;
    using SlideBase::locks_slide_next_lock_val;
    using SlideBase::locks_slides_idx;
    using SlideBase::locks_slides_recalc;
    using SlideBase::mute_state;
    using SlideBase::prepare_slide;
    using SlideBase::record_mutes;
    using SlideBase::speed;
    using SlideBase::step_count;
    using SlideBase::tick_counter;

    static constexpr uint8_t NO_PENDING_SWING_AMOUNT = 0xFF;

    volatile uint8_t pending_swing_amount;

    BasicStepSeqDataTrack() : SlideBase() {
        DataBase::init();
        mute_mask = 0;
        pending_swing_amount = NO_PENDING_SWING_AMOUNT;
    }

    void reset() {
        SlideBase::reset();
        record_mutes = false;
        pending_swing_amount = NO_PENDING_SWING_AMOUNT;
    }

    uint8_t lock_slot_count() const override {
        return static_cast<uint8_t>(LockCount);
    }
    uint8_t swing_amount_value() const override { return swing_amount; }
    int8_t microtiming_value(uint8_t step) const override {
        return microtiming[step];
    }
    void set_microtiming_value(uint8_t step, int8_t value) override {
        microtiming[step] = value;
    }
    uint8_t conditional_id_value(uint8_t step) const override {
        return steps[step].cond_id;
    }
    bool conditional_plock_value(uint8_t step) const override {
        return steps[step].cond_plock;
    }
    void set_conditional_value(uint8_t step, uint8_t condition,
                               bool plock) override {
        auto& descriptor = steps[step];
        if (descriptor.cond_id != condition || descriptor.cond_plock != plock)
            clear_step_oneshot_state(step);
        descriptor.cond_id = condition;
        descriptor.cond_plock = plock;
        // MCL's knob chooses between TRIG and TRIG+LOCK. A LOCK step that
        // came from the Machinedrum stays LOCK while it stays on the lock
        // side, so nudging its microtiming or condition does not change it.
        descriptor.cond_explicit = descriptor.cond_explicit && plock;
    }
    uint8_t condition_mode_value(uint8_t step) const override {
        const auto& descriptor = steps[step];
        return descriptor.cond_lock_only() ? 5 : (descriptor.cond_plock ? 1 : 0);
    }
    void cycle_condition_mode_value(uint8_t step) override {
        auto& descriptor = steps[step];
        // TRIG -> LOCK -> TRIG+LOCK -> TRIG. Also on a step with no
        // condition, as on the Machinedrum: the mode stays with the step and
        // the condition chosen next takes it.
        if (!descriptor.cond_plock) {
            descriptor.cond_plock = true;
            descriptor.cond_explicit = this->plays_lock_only();
        } else if (descriptor.cond_explicit) {
            descriptor.cond_explicit = false;
        } else {
            descriptor.cond_plock = false;
        }
        clear_step_oneshot_state(step);
    }
    uint64_t mute_mask_value() const override { return mute_mask; }
    void clear_step_mute(uint8_t step) override {
        mute_mask &= ~(uint64_t{1} << step);
    }
    void toggle_step_mute(uint8_t step) override {
        mute_mask ^= uint64_t{1} << step;
    }
    bool step_has_lock(uint8_t step, uint8_t lock_idx) const override {
        return lock_idx < LockCount && steps[step].is_lock(lock_idx);
    }
    uint8_t find_param(uint8_t param_id) const override {
        return DataBase::find_param(param_id);
    }
    void clean_params() override { DataBase::clean_params(); }

    void get_mask(uint64_t *_pmask, uint8_t mask_type) const override;
    bool get_step(uint8_t step, uint8_t mask_type) const override;
    void set_step(uint8_t step, uint8_t mask_type, bool val) override;

    void get_step_locks(uint8_t step, uint8_t *params,
                        bool include_all_locks = false) override;
    int16_t effective_timing_offset(uint8_t step, uint16_t tps) const;
    void recalc_slides();
    void find_next_locks(uint8_t curidx, uint8_t step, uint64_t &mask);

    void set_track_pitch(uint8_t step, uint8_t pitch) override;
    void set_track_step(uint8_t step, int8_t microtiming_val,
                        uint8_t velocity = 127);
    bool set_track_locks_i(uint8_t step, uint8_t lockidx, uint8_t value);
    bool set_track_locks(uint8_t step, uint8_t track_param,
                         uint8_t value) override;
    uint8_t get_track_lock(uint8_t step, uint8_t lockidx);
    uint8_t get_track_lock_implicit(uint8_t step, uint8_t param) override;

    void record_track(uint8_t velocity) override;
    void record_track_locks(uint8_t track_param, uint8_t value) override;
    void record_track_pitch(uint8_t pitch);

    void clear_mute();
    virtual void clear_mutes();
    void clear_slide_data();
    void clear_step(uint8_t step) override;
    void clear_step_locks(uint8_t step) override;
    void disable_step_locks(uint8_t step);
    void enable_step_locks(uint8_t step) override;
    uint64_t get_step_locks_mask(uint8_t step);
    void clear_conditional();
    void clear_step_lock(uint8_t step, uint8_t param_id) override;
    void clear_locks() override;
    void clear_track(bool locks = true) override;
    void clear_param_locks(uint8_t param_id) override;
    bool is_param(uint8_t param_id);
    bool owns_sound_data() const override { return false; }
    bool preview_step(uint8_t step) override {
        (void)step;
        return false;
    }

    void set_length(uint8_t len, bool expand = false) override;
    void rotate_left() override { modify_track(STEPSEQ_DIR_LEFT); }
    void rotate_right() override { modify_track(STEPSEQ_DIR_RIGHT); }
    void reverse() override { modify_track(STEPSEQ_DIR_REVERSE); }
    void modify_track(uint8_t dir);

    void set_speed(uint8_t new_speed, uint8_t old_speed = 255,
                   bool timing_adjust = true) override;
    void request_swing_amount_change(uint8_t amount) override;
    void apply_pending_swing_amount();

    void copy_step(uint8_t n, StepSeqStep *step) override;
    void paste_step(uint8_t n, StepSeqStep *step,
                    const uint8_t *source_locks_params = nullptr) override;

    void transpose(int8_t offset) override;
    void clear_step_oneshot_state(uint8_t step) override {
        clear_step_oneshot(step);
    }

protected:
    virtual bool get_default_lock_value(uint8_t param_id, uint8_t &value) const;
    virtual uint8_t velocity_lock_param() const;
    virtual uint8_t pitch_lock_param() const;
    virtual void clear_step_oneshot(uint8_t step);
    virtual void on_modify_track_begin();
};

using StepSeqSlideTrack = BasicStepSeqSlideTrack<STEPSEQ_NUM_LOCKS>;
using StepSeqDataTrack = BasicStepSeqDataTrack<STEPSEQ_NUM_LOCKS>;

#endif // !defined(__AVR__)
#endif // STEP_SEQ_TRACK_H__
