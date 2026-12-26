/* Copyright (c) 2009 - http://ruinwesen.com/ */

#ifndef MDPATTERN_H__
#define MDPATTERN_H__

#include "ElektronPattern.h"
#include "MDParams.h"
#include <inttypes.h>
#if !defined(__AVR__)
#include "SPSXSeqDefines.h"
#endif

//#define MDPATTERN_TOSYSEX_ENABLE

#if !defined(__AVR__)
#define MD_PATTERN_VERSION_SPSX    0x40
#define MD_PATTERN_SCHEMA_SPSX     0x40
#define MD_PATTERN_REVISION_STEPS  0x02
#define MD_PATTERN_LOCK_SLOTS      SPS_PARAMS_PER_TRACK
// Maximum number of distinct param-lock rows the host can transmit in an SPS-X
// pattern. The base ElektronPattern::locks[64][64] array covers rows 0-63;
// Non-AVR MDPattern adds extension storage for rows 64..MAX_LOCK_ROWS-1.
#define MAX_LOCK_ROWS SPS_MAX_LOCK_ROWS

static_assert(MD_PATTERN_LOCK_SLOTS == SPSX_NUM_LOCKS,
              "pattern and SPS-X sequencer lock mappings must match");
static_assert(MD_PATTERN_LOCK_SLOTS == 38,
              "compact SPS-X pattern width changed");
#endif

/**
 * \addtogroup MD Elektron MachineDrum
 *
 * @{
 *
 * \addtogroup md_sysex MachineDrum Sysex Messages
 *
 * @{
 **/

/**
 * \addtogroup md_pattern_global MachineDrum Pattern Message
 * @{
 **/

class MDPattern : public ElektronPattern {
  /**
   * \addtogroup md_pattern_global
   * @{
   **/
public:
  uint8_t origPosition;

  /* SUPER IMPORTANT DO NOT CHANGE THE ORDER OF DECLARATION OF THESE VARIABLES
   */

  /**
   * Stores the trigger patterns for each track as a 64-bit bit mask (bit set:
   *trigger). Use the 64-bit version of the bit-accessing macros to manipulate
   *it.
   **/
  uint64_t trigPatterns[16];
  /**
   * Stores the lockPattern for each track as a bit mask (bit set:
   *parameter is locked). uint64_t on hosted/rp2040 builds supports the full
   *SPS-X parameter range.
   **/
#if !defined(__AVR__)
  uint64_t lockPatterns[16];
#else
  uint32_t lockPatterns[16];
#endif

  /** Stores the accent pattern as a 64-bit bitmask. **/
  uint64_t accentPattern;
  /** Stores the accent pattern as a 64-bit bitmask. **/
  uint64_t slidePattern;
  /** Stores the accent pattern as a 64-bit bitmask. **/
  uint64_t swingPattern;
  /** Stores the swing amount as a 32-bit value. **/
  uint32_t swingAmount;

  uint8_t accentAmount;
  uint8_t patternLength;
  uint8_t doubleTempo;
  uint8_t scale;

  uint8_t kit;
  uint8_t numLockedRows; // unused

  uint32_t accentEditAll;
  uint32_t slideEditAll;
  uint32_t swingEditAll;
  uint64_t accentPatterns[16];
  uint64_t slidePatterns[16];
  uint64_t swingPatterns[16];

#if !defined(__AVR__)
  uint16_t numRows;
  // paramLocks holds row indices (0..MAX_LOCK_ROWS-1). int16_t needed since
  // SPS-X patterns can carry > 127 lock rows.
  int16_t paramLocks[16][SPS_PARAMS_PER_TRACK];
#else
  uint8_t numRows;
  int8_t paramLocks[16][24];
#endif

  bool isExtraPattern;

#if !defined(__AVR__)
  /** SPS-X extension fields (hosted/RP2040 only) **/
  uint8_t version;
  bool ext_relative_timing;
  // The MD clock stays separate from the timing MCL imports into tracks.
  uint8_t ext_master_length = 0;
  uint8_t ext_all_length = 0;      // received ALL length before track clamping
  uint8_t ext_master_speed = 0xff; // 0xff = legacy shared ALL/MASTER timing
  bool ext_step_change = false;    // chain_change holds a step interval index
  int8_t ext_microtiming[16][64];
  uint8_t ext_step_flags[16][64];
  // The second bit of each step's condition mode, one bit per step: MDX's
  // explicit TRIG and, with the plock flag, LOCK. Bit 14 of a condition word.
  uint64_t ext_condition_mode_high[16];
  uint8_t ext_locks_params[16][MD_PATTERN_LOCK_SLOTS];
  uint8_t ext_track_lengths[16];
  uint8_t ext_track_speeds[16];
  uint16_t patternTempo;
  uint8_t chain_change;
  // Canonical compact settings retained by hosted/RP2040 MCL so a receive/send
  // round-trip remains lossless.
  uint8_t ext_scale_mode;
  uint8_t ext_tempo_multiplier;
  uint8_t ext_chain_row;
  uint8_t ext_chain_loops;

  /** Extended lock rows (64..MAX_LOCK_ROWS-1). Base class locks[64][64]
   *  covers the first 64 rows; this array extends storage for current SPS-X
   *  patterns with deep automation. ext_lockTracks/ext_lockParams hold the
   *  matching track (0-15) and parameter (0-37) of each extended row, or -1,
   *  so one byte each is enough, as for the first 64 rows. The RP2040 build
   *  has no RAM to spare: 16-bit entries here cost it 1,088 bytes.
   *  Memory cost: about 34 KiB on hosted/rp2040 builds. **/
  int8_t  ext_locks[MAX_LOCK_ROWS - 64][64];
  int8_t  ext_lockTracks[MAX_LOCK_ROWS - 64];
  int8_t  ext_lockParams[MAX_LOCK_ROWS - 64];
#endif

#if !defined(__AVR__)
  /** Return a pointer to the 64-step int8_t row for the given lock row index.
   *  Rows 0..63 live in the base ElektronPattern::locks; rows 64..MAX_LOCK_ROWS-1
   *  live in MDPattern::ext_locks. */
  inline int8_t *lock_row(uint16_t row) {
    return (row < 64) ? (int8_t*)locks[row] : ext_locks[row - 64];
  }
  inline const int8_t *lock_row(uint16_t row) const {
    return (row < 64) ? (const int8_t*)locks[row]
                      : ext_locks[row - 64];
  }
#else
  // AVR has no ext_locks; only rows 0..63 exist. Provided so the encoder
  // doesn't need #ifdef branches at every access site.
  inline int8_t *lock_row(uint8_t row) { return (int8_t*)locks[row]; }
#endif
#if !defined(__AVR__)
  /** The length and speed a track plays: its own, or the pattern's. */
  uint8_t trackLength(uint8_t track) const {
    return ext_track_lengths[track] ? ext_track_lengths[track]
                                    : patternLength;
  }
  uint8_t trackSpeed(uint8_t track) const {
    return ext_track_speeds[track] != 0xff ? ext_track_speeds[track]
                                           : doubleTempo;
  }
  inline int16_t lock_track(uint16_t row) const {
    return (row < 64) ? (int16_t)lockTracks[row] : ext_lockTracks[row - 64];
  }
  inline int16_t lock_param(uint16_t row) const {
    return (row < 64) ? (int16_t)lockParams[row] : ext_lockParams[row - 64];
  }
  inline void set_lock_track_param(uint16_t row, int16_t track, int16_t param) {
    if (row < 64) {
      lockTracks[row] = (int8_t)track;
      lockParams[row] = (int8_t)param;
    } else {
      ext_lockTracks[row - 64] = (int8_t)track;
      ext_lockParams[row - 64] = (int8_t)param;
    }
  }
#endif

  /** ElektronPattern implementation */

  uint8_t getPosition() override { return origPosition; }
  void setPosition(uint8_t _pos) override { origPosition = _pos; }

  uint8_t getLength() override { return patternLength; }
  void setLength(uint8_t _len) override { patternLength = _len; }

  uint8_t getKit() override { return kit; }
  void setKit(uint8_t _kit) override { kit = _kit; }

  bool isEmpty() override {
    for (uint8_t track = 0; track < 16; ++track) {
      if (trigPatterns[track]) {
        return false;
      }
    }
    return true;
  }
  bool isTrackEmpty(uint8_t track) override;
  bool isTrigSet(uint8_t track, uint8_t trig) override {
    if (track >= 16 || trig >= 64) return false;
    return IS_BIT_SET64(trigPatterns[track], trig);
  }

  void clearPattern() override;
#if !defined(__AVR__)
  ep_lock_idx_t getLockIdx(uint8_t track, uint8_t param) override {
    return (track < 16 && param < SPS_PARAMS_PER_TRACK)
               ? paramLocks[track][param]
               : -1;
  }
  void setLockIdx(uint8_t track, uint8_t param,
                  ep_lock_idx_t value) override {
    if (track < 16 && param < SPS_PARAMS_PER_TRACK)
      paramLocks[track][param] = value;
  }
  void clearLockPattern(ep_lock_idx_t lock) override;
  bool addLock(uint8_t track, uint8_t step, uint8_t param,
               uint8_t value) override;
  void clearLock(uint8_t track, uint8_t step, uint8_t param) override;
  uint8_t getLock(uint8_t track, uint8_t step, uint8_t param) override;
  ep_lock_idx_t getNextEmptyLock() override;
  void cleanupLocks() override;
#endif
  /*
  virtual void clearTrack(uint8_t track);

  virtual void setTrig(uint8_t track, uint8_t trig) {
    SET_BIT64(trigPatterns[track], trig);
  }
  virtual void setNote(uint8_t track, uint8_t step, uint8_t pitch);
  virtual void clearTrig(uint8_t track, uint8_t trig);

  virtual int8_t getLockIdx(uint8_t track, uint8_t param);
  virtual void setLockIdx(uint8_t track, uint8_t param, int8_t value);
  */
  void recalculateLockPatterns() override;
  /** ElektronSysexObject implementation */
  bool fromSysex(MidiClass *midi) override;
  uint16_t toSysex(ElektronDataToSysexEncoder *encoder) override;

#if !defined(__AVR__)
  bool fromSysex40(const SysexView &sysex);
  uint16_t toSysex40(ElektronDataToSysexEncoder *encoder);
#endif

  MDPattern(bool _init = true) : ElektronPattern(_init) {
    maxSteps = 64;
#if !defined(__AVR__)
    maxParams = SPS_PARAMS_PER_TRACK;
#else
    maxParams = 24;
#endif
    maxTracks = 16;
    // Total addressable lock rows. Base ElektronPattern storage covers the
    // first 64; MDPattern's overrides route normal editing operations to
    // ext_locks for rows 64..MAX_LOCK_ROWS-1.
#if !defined(__AVR__)
    maxLocks = MAX_LOCK_ROWS;
#else
    maxLocks = 64;
#endif

    isExtraPattern = false;
  }

  /* XXX TODO extra pattern 64 */

  uint16_t toSysex();

  void clear_step_locks(uint8_t track, uint8_t step);

  /**
   * Swap two tracks of the patterns by copying hits, param locks and
   * other information from one to the other. The kit information of
   * course needs to be swapped separately.
   **/
  void swapTracks(uint8_t srcTrack, uint8_t dstTrack);

  /**
   * Reverse a track in a pattern.
   **/
  void reverseTrack(uint8_t track);

  /**
   * Reverse the whole pattern.
   **/
  void reversePattern();

  /**
   * Block-reverse a track in the pattern. The track is first
   * separated into groups of blocKSize hits, and those blocks are
   * then reversed. For example, reversing the 16 step pattern with
   * block size 4 would result in :
   *
   * 0 1 2 3  4 5 6 7  8 9 a b  c d e f ->
   * c d e f  8 9 a b  4 5 6 7  0 1 2 3
   *
   * The same pattern reversed with a slice length of 3 would result in:
   *
   * 0 1 2  3 4 5  6 7 8  9 0 a  b c d  e f
   * e f  b c d  9 0 a  6 7 8  3 4 5  0 1 2
   *
   **/
  void reverseBlockTrack(uint8_t track, uint8_t blockSize);

  /**
   * Block-reverse the whole pattern.
   **/
  void reverseBlockPattern(uint8_t blockSize);

  /* @} */
};

#endif /* MDPATTERN_H__ */
