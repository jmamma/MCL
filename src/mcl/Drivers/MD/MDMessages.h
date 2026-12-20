/* Copyright (c) 2009 - http://ruinwesen.com/ */

#ifndef MDMESSAGES_H__
#define MDMESSAGES_H__

#include "platform.h"
#include "MDPattern.h"
#include "MDParams.h"
#include "MDKitRouting.h"
#include "MDTuning.h"

#define MDX_KIT_VERSION     64
#define SPSX_KIT_VERSION    65
#define MDX_GLOBAL_VERSION    6
#define SPSX_GLOBAL_VERSION   0x40

constexpr bool mdGlobalWireVersionSupported(uint8_t version) {
  return (version >= 1 && version <= MDX_GLOBAL_VERSION) || version == SPSX_GLOBAL_VERSION;
}

static constexpr uint8_t SPS_USER_BUS_FX_COUNT = 3;
static constexpr uint8_t SPS_USER_FX_PARAM_COUNT = 8;
static constexpr uint8_t SPS_USER_FX_DEFAULT_PARAM = 64;
static constexpr uint8_t SPSX_KIT_PARAMS_PER_TRACK = 38;

constexpr uint16_t mdKit7BitEncodedSize(uint16_t rawBytes) {
  return static_cast<uint16_t>(rawBytes + (rawBytes + 6) / 7);
}

constexpr bool mdKitWireVersionSupported(uint8_t version) {
  return (version >= 1 && version <= 4) || version == MDX_KIT_VERSION ||
         version == SPSX_KIT_VERSION;
}

constexpr uint16_t mdKitParamsPerTrackForVersion(uint8_t version) {
  return version == SPSX_KIT_VERSION ? SPSX_KIT_PARAMS_PER_TRACK : MD_PARAMS_PER_TRACK;
}

constexpr uint16_t mdKitLfoARawSizeForVersion(uint8_t version) {
  return version == 1 ? 0x340
       : version == 2 ? 11 * 36
       : version == SPSX_KIT_VERSION ? 16 * 9 : 16 * 36;
}

constexpr uint16_t mdKitWireSizeForVersion(uint8_t version) {
  return !mdKitWireVersionSupported(version) ? 0
       : static_cast<uint16_t>(
             1 + 5 + 3 +
             1 + 16 +
             16 * mdKitParamsPerTrackForVersion(version) + 16 +
             mdKit7BitEncodedSize(16 * sizeof(uint32_t)) +
             mdKit7BitEncodedSize(mdKitLfoARawSizeForVersion(version)) +
             32 + mdKit7BitEncodedSize(32) +
             (version == SPSX_KIT_VERSION
                  ? mdKit7BitEncodedSize(16 * 9)
                  : 0) +
             (version == SPSX_KIT_VERSION
                  ? (SPS_USER_BUS_FX_COUNT + 1) * SPS_USER_FX_PARAM_COUNT + 16
                  : 0) +
             5);
}

constexpr uint16_t mdKitChecksumLengthForVersion(uint8_t version) {
  return mdKitWireSizeForVersion(version) == 0
             ? 0
             : static_cast<uint16_t>(mdKitWireSizeForVersion(version) - 7);
}

static_assert(mdKitWireSizeForVersion(4) == 1233,
              "stock kit wire size changed");
static_assert(mdKitWireSizeForVersion(MDX_KIT_VERSION) == 1233,
              "MDX kit wire size changed");
static_assert(mdKitWireSizeForVersion(SPSX_KIT_VERSION) == 1176,
              "SPS-X v65 kit wire size changed");

extern uint8_t machinedrum_sysex_hdr[5];
extern const int8_t md_standard_drum_mapping[16] PROGMEM;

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
 * \addtogroup md_sysex_global MachineDrum Global Message
 * @{
 **/

/**
 * This class stores the global settings of the machinedrum, which comprises:
 *
 * - MIDI channel and clock and trigger settings
 * - MachineDrum clock configuration
 * - routing of the individual tracks to the audio outputs
 * - gate, sensitivity and levels of the audio inputs
 **/

class MDGlobalLight {
public:
  MDGlobalLight() { 
    init();
  }

  void init() {
    memcpy_P(drumMapping, md_standard_drum_mapping, sizeof(drumMapping));
  }

  uint8_t drumRouting[16];
  int8_t drumMapping[16];
  uint8_t baseChannel;

  uint16_t tempo;
  uint8_t extendedMode;
  bool clockIn;
  bool clockOut;
  bool transportIn;
  bool transportOut;
  bool localOn;

  uint8_t programChange;
  uint8_t trigMode;
  uint8_t channelMode = 0;
};

class MDGlobal: public ElektronSysexObject {
  /**
   * \addtogroup md_sysex_global
   * @{
   **/

public:
  /* DO NOT CHANGE THE ORDER OF DECLARATION OF THESE VARIABLES. */

  /** Original position of the global inside the MD (0 to 7). **/
  uint8_t origPosition;
  /** Stores the audio output for each track. **/
  uint8_t drumRouting[16];
  /** Stores the MIDI pitch that triggers each track. **/
  int8_t drumMapping[16];
  /** Stores the MIDI pitch that triggers each pattern. **/
  uint8_t keyMap[128] = {
      255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
      255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
      255, 255, 255, 255, 255, 255, 0,   255, 1,   255, 2,   3,   255, 4,   255,
      5,   255, 6,   7,   255, 8,   255, 9,   10,  255, 11,  255, 12,  255, 13,
      14,  255, 15,  255, 16,  17,  255, 18,  255, 19,  255, 20,  21,  255, 22,
      255, 23,  24,  255, 25,  255, 26,  255, 27,  28,  255, 29,  255, 30,  31,
      255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
      255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
      255, 255, 255, 255, 255, 255, 255, 255};

  /** The MIDI base channel of the MachineDrum. **/
  uint8_t baseChannel;
  uint8_t unused;

  uint16_t tempo;
  uint8_t extendedMode;
  bool clockIn;
  bool clockOut;
  bool transportIn;
  bool transportOut;
  bool localOn;

  uint8_t drumLeft;
  uint8_t drumRight;
  uint8_t gateLeft;
  uint8_t gateRight;
  uint8_t senseLeft;
  uint8_t senseRight;
  uint8_t minLevelLeft;
  uint8_t minLevelRight;
  uint8_t maxLevelLeft;
  uint8_t maxLevelRight;

  uint8_t programChange;
  uint8_t trigMode;
  uint8_t seqTempoMode;
  uint8_t channelMode;

  MDGlobal() : ElektronSysexObject() {};

  virtual uint8_t getPosition() { return origPosition; }
  virtual void setPosition(uint8_t pos) { origPosition = pos; }
  virtual bool fromSysex(MidiClass *midi);
  virtual uint16_t toSysex(ElektronDataToSysexEncoder *encoder);
  /* @} */
};

/* @} */

/**
 * \addtogroup md_sysex_kit MachineDrum Kit Message
 * @{
 **/

/**
 * This class stores the LFO settings for a track, inside the Kit object.
 **/
class ATTR_PACKED() MDLFO {
  /**
   * \addtogroup md_sysex_kit
   * @{
   **/

public:
  /* DO NOT CHANGE THE ORDER OF DECLARATION OF THESE PARAMETERS */

  /** The destination track of this LFO. **/
  uint8_t destinationTrack;
  /** The destination parameter of this LFO. **/
  uint8_t destinationParam;
  /** The first shape of this LFO. **/
  uint8_t shape1;
  /** The second shape of this LFO. **/
  uint8_t shape2;
  /** The LFO type. **/
  uint8_t type;
  /** The internal state of the LFO, must not all be 0!. **/
  uint8_t state[31];
  /** The LFO speed. **/
  uint8_t speed;
  /** The LFO depth. **/
  uint8_t depth;
  /** The LFO mix setting. **/
  uint8_t mix;

  void ensure_lfsr_magic() {
    uint8_t *lfo_state = state + 5 + 18;
    if (!(lfo_state[0] | lfo_state[1] | lfo_state[2] | lfo_state[3])) {
      lfo_state[2] = 0x9a;
      lfo_state[3] = 0x02;
    }
  }

  void init(uint8_t track) {
    memset(&destinationTrack,0,sizeof(MDLFO));
    destinationTrack = track;
    speed = 64;
    ensure_lfsr_magic();
  }
  /* @} */
};

/**
 * MDX refuses a Kit with an LFO aimed at a track or parameter that doesn't
 * exist, and an old project can hold one. Such an LFO gets the default MDX
 * gives it: the track itself, parameter 0, shapes 0 and 4, type FREE.
 * `header` is the destination track, destination parameter, shapes and type.
 **/
void md_repair_lfo_header(uint8_t *header, uint8_t track);

/**
 * The machine record stored before track storage version 6 and sound file
 * version 2001: 24 parameters and no LFO-B or output routing.
 **/
class ATTR_PACKED() MDMachineV1 {
public:
  uint8_t params[MD_PARAMS_PER_TRACK];
  uint8_t track;
  uint8_t level;
  uint32_t model;
  MDLFO lfo;
  uint8_t trigGroup;
  uint8_t muteGroup;

  void init() {
    memset(params, 0, MD_PARAMS_PER_TRACK);
    params[10] = 64;
    params[11] = 64;
    params[13] = 127;
    params[17] = 127;
    params[18] = 64;
    params[21] = 64;
    level = 127;
    model = GND_MODEL;
    trigGroup = 127;
    muteGroup = 127;
    lfo.init(track);
  }
};

/**
 * This class stores the complete settings for a track inside the Kit object.
 **/
class ATTR_PACKED() MDMachine {
  /**
   * \addtogroup md_sysex_kit
   * @{
   **/

public:
  uint8_t params[SPS_PARAMS_PER_TRACK];
  uint8_t track;
  uint8_t level;
  uint32_t model;
  MDLFO lfo;
  uint8_t trigGroup;
  uint8_t muteGroup;
  /** LFO-B destination track, destination parameter, shapes and type. **/
  uint8_t lfoB[5];
  /** Kit output routing: 0...5 = A...F, 6 = MAIN, 127 = GLOBAL. **/
  uint8_t outputRouting;

  /** Defaults for parameters 24...37, LFO-B and routing; needs `track`. **/
  void init_extended();
  /** Widen a record read in the MDMachineV1 layout, in place. **/
  void upgrade_v1();
  /** md_repair_lfo_header for LFO-A and LFO-B. **/
  void repair_lfos(uint8_t track);

#if defined(__AVR__)
  void scale_vol(uint8_t scale);
  uint8_t normalize_level();
#else
  void scale_vol(float scale);
  float normalize_level();
#endif
  void init() {
    memset(params, 0, MD_PARAMS_PER_TRACK);
    params[10] = 64;
    params[11] = 64;
    params[13] = 127;
    params[17] = 127;
    params[18] = 64;
    params[21] = 64;
    level = 127;
    model = GND_MODEL;
    trigGroup = 127;
    muteGroup = 127;
    lfo.init(track);
    init_extended();
  }

  uint8_t get_model();
  bool get_tonal();
  uint8_t get_tuning() const { return mdTuningFromModel(model); }

  uint32_t get_model_raw() {
    return model & MD_MODEL_TUNING_MASK;
  }
  /* @} */
};

#if !defined(__AVR__)
class ATTR_PACKED() SPSMachine {
public:
  uint8_t params[SPS_PARAMS_PER_TRACK];
  uint8_t track;
  uint8_t level;
  uint32_t model;
  MDLFO lfos[2];   // [0] = LFO-A, [1] = LFO-B
  uint8_t trigGroup;
  uint8_t muteGroup;
  uint8_t outputRouting;

  void scale_vol(float scale);
  float normalize_level();
  void init() {
    uint8_t init_params[MD_PARAMS_PER_TRACK] = { 0, 0, 0, 0,
               0, 0, 0, 0,
               0, 0, 64, 64,
               0, 127, 0, 0,
               0, 127, 64, 0,
               0, 64, 0, 0 };
    memset(params, 0, sizeof(params));
    memcpy(params, init_params, MD_PARAMS_PER_TRACK);
    params[MODEL_ENVDCY]  = 127;
    params[MODEL_ENVMIX]  = 127;
    params[MODEL_LFO2SPD] = 64;
    params[MODEL_RTIM]    = MD_RTIM_FASTEST_INDEX;
    params[MODEL_RENV]    = 1;
    level = 127;
    model = GND_MODEL;
    trigGroup = 127;
    muteGroup = 127;
    outputRouting = MD_KIT_ROUTE_GLOBAL;
    lfos[0].init(track);
    lfos[1].init(track);
  }

  uint8_t get_model();
  bool get_tonal();
  uint8_t get_tuning() const { return mdTuningFromModel(model); }

  uint32_t get_model_raw() {
    return model & MD_MODEL_TUNING_MASK;
  }
};
#endif

static_assert(sizeof(MDMachineV1) == MD_PARAMS_PER_TRACK + 1 + 1 + 4 + sizeof(MDLFO) + 1 + 1,
              "MDMachineV1 is the stored layout of older tracks and sounds");
static_assert(sizeof(MDMachine) == SPS_PARAMS_PER_TRACK + 1 + 1 + 4 + sizeof(MDLFO) + 1 + 1 + 5 + 1,
              "MDMachine layout changed — MDTrack on-disk format will break, bump its storage version");
#if !defined(__AVR__)
static_assert(sizeof(SPSMachine) == SPS_PARAMS_PER_TRACK + 1 + 1 + 4 + 2 * sizeof(MDLFO) + 1 + 1 + 1,
              "SPSMachine layout changed — SPSXTrack on-disk format will break");
#endif

#if 0
static constexpr uint8_t MD_KIT_PARAMS_PER_TRACK = MD_PARAMS_PER_TRACK;
#else
static constexpr uint8_t MD_KIT_PARAMS_PER_TRACK = SPS_PARAMS_PER_TRACK;
#endif

/**
 * This class stores the settings for a complete kit on the
 * machinedrum, including effect and machine settings.
 **/
class MDKit: public ElektronSysexObject {
  /**
   * \addtogroup md_sysex_kit
   * @{
   **/

public:

  uint8_t origPosition;
  char name[17];

  /** The parameters for each track. **/
  uint8_t params[16][MD_KIT_PARAMS_PER_TRACK];
  /** Duplicate params not included in the origin MD structure */
  uint8_t params_orig[16][MD_KIT_PARAMS_PER_TRACK];
  /** The levels of each track. **/
  uint8_t levels[16];
  /** The selected drum model for each track. **/
  uint32_t models[16];
  /** The LFO-A settings for each track. **/
  MDLFO lfos[16];
  /** Copy the LFO-A settings of a track into or out of a stored machine. **/
  void get_lfo(uint8_t track, MDLFO *lfo) const;
  void set_lfo(uint8_t track, const MDLFO *lfo);
  /** Copy the LFO-B settings and output routing of a track likewise. **/
  void get_ext(uint8_t track, MDMachine *machine) const;
  void set_ext(uint8_t track, const MDMachine *machine);
#if !defined(__AVR__)
  /** The LFO-B settings for each track (SPS-X kits only). **/
  MDLFO lfosB[16];
#endif
  /** The settings of the reverb effect. **/
  uint8_t reverb[8];
  /** The settings of the delay effect. **/
  uint8_t delay[8];
  /** The settings of the EQ effect. **/
  uint8_t eq[8];
  /** The settings of the compressor effect. **/
  uint8_t dynamics[8];
#if !defined(__AVR__)
  /** Kit-scoped parameters for three routed bus effects and one post effect. **/
  uint8_t userBusFx[SPS_USER_BUS_FX_COUNT][SPS_USER_FX_PARAM_COUNT];
  uint8_t userPostFx[SPS_USER_FX_PARAM_COUNT];
  uint8_t userBusFxOrig[SPS_USER_BUS_FX_COUNT][SPS_USER_FX_PARAM_COUNT];
  uint8_t userPostFxOrig[SPS_USER_FX_PARAM_COUNT];
  uint8_t outputRouting[16]{127,127,127,127,127,127,127,127,127,127,127,127,127,127,127,127};
  uint8_t outputRoutingOrig[16]{127,127,127,127,127,127,127,127,127,127,127,127,127,127,127,127};
#endif
  /** Duplicate fx params not included in the origin MD structure */
  uint8_t fx_orig[4][9];
  /** The trig group selected for each track (255: OFF). **/
  uint8_t trigGroups[16];
  /** The mute group selected for each track (255: OFF). **/
  uint8_t muteGroups[16];

  MDKit(): ElektronSysexObject() {}

  virtual bool fromSysex(MidiClass *midi);
  virtual uint16_t toSysex(ElektronDataToSysexEncoder *encoder);

  uint16_t toSysex();
  /**
   * Swap two machines.
   **/
  void swapTracks(uint8_t srcTrack, uint8_t dstTrack);

  void init_eq();
  void init_dynamix();
#if !defined(__AVR__)
  void init_user_fx();
#endif
  uint8_t *fx_params(uint8_t fx);

  virtual uint8_t getPosition() { return origPosition; }
  virtual void setPosition(uint8_t pos) { origPosition = pos; }

  uint8_t get_model(uint8_t track);
  bool get_tonal(uint8_t track);
  uint8_t get_tuning(uint8_t track) const { return mdTuningFromModel(models[track]); }
  uint8_t get_fx_param(uint8_t fx, uint8_t param) {
    uint8_t *params = fx_params(fx);
    return params == nullptr ? 255 : params[param];
  }
  /* @} */
};

/* @} */

/**
 * \addtogroup md_sysex_song MachineDrum Song Message
 * @{
 **/

/**
 * This class stores a single row in a song.
 **/
class MDRow {
  /**
   * \addtogroup md_sysex_song
   * @{
   **/

public:
  /* DO NOT CHANGE THE ORDER OF DECLARATION OF THESE VARIABLES. */
  uint8_t pattern;
  uint8_t kit;
  uint8_t loopTimes;
  uint8_t jump;
  uint16_t mutes;
  uint16_t tempo;
  uint8_t startPosition;

  /* @} */
};

/**
 * This class stores a song of the MachineDrum.
 **/
class MDSong: public ElektronSysexObject {
  /**
   * \addtogroup md_sysex_song
   * @{
   **/

public:
  uint8_t origPosition;
  char name[17];
  MDRow rows[256];
  uint8_t numRows;

  virtual bool fromSysex(MidiClass *midi);
  virtual uint16_t toSysex(ElektronDataToSysexEncoder *encoder);

  virtual uint8_t getPosition() { return origPosition; }
  virtual void setPosition(uint8_t pos) { origPosition = pos; }

  /* @} */
};

/* @} */

#endif /* MDMESSAGES_H__ */
