#ifndef STEP_SEQ_DEFINES_H__
#define STEP_SEQ_DEFINES_H__

#if !defined(__AVR__)

#include <stdint.h>
#include "platform.h"
#include "Sequencer/SeqDefines.h"

extern uint8_t get_random_byte();

// ============================================================================
// Step Sequencer Interpolation
// ============================================================================
// Four subdivisions per MIDI pulse: 24 ticks per 16th note. Each tick is
// exactly one musical 1/384-note timing unit.
#define STEPSEQ_SEQ_INTERPOLATION 4
#define STEPSEQ_LEGACY_SEQ_INTERPOLATION 2

// Ticks per step at 1X speed (6 * interpolation).
#define STEPSEQ_TICKS_PER_STEP_1X (6 * STEPSEQ_SEQ_INTERPOLATION)
static_assert(STEPSEQ_TICKS_PER_STEP_1X == 24,
              "step sequencer requires exact 1/384-note timing units");

// ============================================================================
// Lock Params
// ============================================================================
// Generic/TBD step tracks retain their established 34-slot contract. SPS-X
// supplies its wider lock count through a specialized hosted-only type.
#define STEPSEQ_NUM_LOCKS 34

// ============================================================================
// Speed Multipliers (same enum values as MCL, different tick counts)
// ============================================================================
#define STEPSEQ_SPEED_1X   0
#define STEPSEQ_SPEED_2X   1
#define STEPSEQ_SPEED_3_4X 2
#define STEPSEQ_SPEED_3_2X 3
#define STEPSEQ_SPEED_1_2X 4
#define STEPSEQ_SPEED_1_4X 5
#define STEPSEQ_SPEED_1_8X 6
#define STEPSEQ_SPEED_4X   7

// ============================================================================
// Mask types
// ============================================================================
#define STEPSEQ_MASK_PATTERN 0
#define STEPSEQ_MASK_MUTE 1
#define STEPSEQ_MASK_SWING 2
#define STEPSEQ_MASK_SLIDE 3
#define STEPSEQ_MASK_LOCK 4
#define STEPSEQ_MASK_LOCKS_ON_STEP 5

// ============================================================================
// Mute state
// ============================================================================
#define STEPSEQ_MUTE_ON 1
#define STEPSEQ_MUTE_OFF 0

// ============================================================================
// Trig conditional results
// ============================================================================
#define STEPSEQ_TRIG_FALSE 0
#define STEPSEQ_TRIG_TRUE 1
#define STEPSEQ_TRIG_ONESHOT 3

// Conditional IDs are shared with the compact MCL/MD encoding.
#define STEPSEQ_COND_100PCT     SEQ_COND_100PCT
#define STEPSEQ_COND_10PCT      SEQ_COND_10PCT
#define STEPSEQ_COND_25PCT      SEQ_COND_25PCT
#define STEPSEQ_COND_33PCT      SEQ_COND_33PCT
#define STEPSEQ_COND_50PCT      SEQ_COND_50PCT
#define STEPSEQ_COND_66PCT      SEQ_COND_66PCT
#define STEPSEQ_COND_75PCT      SEQ_COND_75PCT
#define STEPSEQ_COND_90PCT      SEQ_COND_90PCT

#define STEPSEQ_COND_ONESHOT    SEQ_COND_ONESHOT
#define STEPSEQ_COND_FIRST      SEQ_COND_FIRST
#define STEPSEQ_COND_NOT_FIRST  SEQ_COND_NOT_FIRST
#define STEPSEQ_COND_FILL       SEQ_COND_FILL
#define STEPSEQ_COND_NOT_FILL   SEQ_COND_NOT_FILL
#define STEPSEQ_COND_PRE        SEQ_COND_PRE
#define STEPSEQ_COND_NOT_PRE    SEQ_COND_NOT_PRE
#define STEPSEQ_COND_NEI        SEQ_COND_NEI
#define STEPSEQ_COND_NOT_NEI    SEQ_COND_NOT_NEI

#define STEPSEQ_COND_ITER_BASE  SEQ_COND_ITER_BASE
#define STEPSEQ_COND_ITER_MAX   SEQ_COND_ITER_MAX

#define STEPSEQ_NUM_TRIG_CONDITIONS SEQ_NUM_TRIG_CONDITIONS

// Retrig infinite sentinel.
#define STEPSEQ_RETRIG_INFINITE 255

// ============================================================================
// Steps and lock slots
// ============================================================================
#define STEPSEQ_NUM_STEPS 64
#define STEPSEQ_NUM_LOCK_SLOTS 256

// Default swing mask: every second step (off-beats).
#define STEPSEQ_DEFAULT_SWING_MASK 0xAAAAAAAAAAAAAAAAULL

// ============================================================================
// Editing directions
// ============================================================================
#define STEPSEQ_DIR_LEFT 0
#define STEPSEQ_DIR_RIGHT 1
#define STEPSEQ_DIR_REVERSE 2

// ============================================================================
// RTIM lookup table: ticks per retrig at 96 PPQN
// ============================================================================
#define STEPSEQ_RTIM_COUNT 15
static const uint16_t STEPSEQ_RTIM_TICKS_96PPQN[STEPSEQ_RTIM_COUNT] = {
    1, 2, 3, 4, 6, 8, 12, 16, 24, 32, 48, 64, 96, 128, 192
};

// ============================================================================
// Bit manipulation helpers
// ============================================================================
#define STEPSEQ_SET_BIT64(mask, bit) ((mask) |= (1ULL << (bit)))
#define STEPSEQ_CLEAR_BIT64(mask, bit) ((mask) &= ~(1ULL << (bit)))
#define STEPSEQ_IS_BIT_SET64(mask, bit) (((mask) >> (bit)) & 1ULL)

#define STEPSEQ_SET_BIT16(mask, bit) ((mask) |= (1U << (bit)))
#define STEPSEQ_CLEAR_BIT16(mask, bit) ((mask) &= ~(1U << (bit)))
#define STEPSEQ_IS_BIT_SET16(mask, bit) (((mask) >> (bit)) & 1U)

#define STEPSEQ_ROTATE_LEFT(mask, len) do { \
    uint64_t msb = ((mask) >> ((len) - 1)) & 1ULL; \
    (mask) = (((mask) << 1) | msb) & ((1ULL << (len)) - 1); \
} while (0)

#define STEPSEQ_ROTATE_RIGHT(mask, len) do { \
    uint64_t lsb = (mask) & 1ULL; \
    (mask) = (((mask) >> 1) | (lsb << ((len) - 1))) & ((1ULL << (len)) - 1); \
} while (0)

// ============================================================================
// Utility functions
// ============================================================================
inline uint64_t stepseq_reverse_mask64(uint64_t mask, uint8_t len) {
    uint64_t result = 0;
    for (uint8_t i = 0; i < len; i++) {
        if (mask & (1ULL << i)) {
            result |= (1ULL << (len - 1 - i));
        }
    }
    return result;
}

inline uint8_t stepseq_popcount(uint64_t x) {
    x = x - ((x >> 1) & 0x5555555555555555ULL);
    x = (x & 0x3333333333333333ULL) + ((x >> 2) & 0x3333333333333333ULL);
    x = (x + (x >> 4)) & 0x0F0F0F0F0F0F0F0FULL;
    return (uint8_t)((x * 0x0101010101010101ULL) >> 56);
}

inline int16_t stepseq_microtiming_to_ticks(int8_t mt, uint16_t tps, bool relative = false) {
    if (!mt || tps <= 1) return 0;
    const int range = relative ? 23 : (tps > 24 ? 23 : tps - 1);
    const int magnitude = mt < 0 ? -int(mt) : int(mt);
    int ticks = (magnitude * range + 64) >> 7;
    if (relative && tps != 24) {
        ticks = (ticks * tps + 12) / 24;
        if (ticks >= tps) ticks = tps - 1;
        if (!ticks) ticks = 1;
    }
    return int16_t(mt < 0 ? -ticks : ticks);
}

inline int8_t stepseq_ticks_to_microtiming(int16_t ticks, uint16_t tps, bool relative = false) {
    if (!ticks || tps <= 1) return 0;
    const int range = relative ? 23 : (tps > 24 ? 23 : tps - 1);
    int magnitude = ticks < 0 ? -int(ticks) : int(ticks);
    if (relative) magnitude = (magnitude * 24 + tps / 2) / tps;
    // Both extremes use 127. INT8_MIN is reserved.
    const int encoded = magnitude >= range ? 127 : (magnitude * 128 + range / 2) / range;
    return int8_t(ticks < 0 ? -encoded : encoded);
}

inline uint8_t stepseq_cond_iter_encode(uint8_t x, uint8_t y) {
    return seq_cond_iter_encode(x, y);
}

inline bool stepseq_cond_iter_decode(uint8_t cond, uint8_t &x, uint8_t &y) {
    return seq_cond_iter_decode(cond, x, y);
}

inline uint8_t stepseq_get_random_byte() {
    return get_random_byte();
}

#endif // !defined(__AVR__)
#endif // STEP_SEQ_DEFINES_H__
