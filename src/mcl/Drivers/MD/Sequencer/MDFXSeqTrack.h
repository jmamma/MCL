/* Justin Mammarella jmamma@gmail.com 2018 */

#ifndef MDFXSEQTRACK_H__
#define MDFXSEQTRACK_H__

#include "MCLMemory.h"
// #include "Devices/MidiActivePeering.h"
#include "MidiUartParent.h"
#include "platform.h"

class MDFXSeqTrack : public SeqTrack {

public:
  // Set on the tick that prepares standalone FX. The next tick mounts
  // the sequencer buffer before clearing this flag for the grid task.
  volatile bool activation_queued = false;

  MDFXSeqTrack() { SeqTrack::reset(); }

  ALWAYS_INLINE() bool seq() {
    uint8_t ticks_per_step = get_ticks_per_step();
    mod12_counter++;
    if (mod12_counter == ticks_per_step) {
      mod12_counter = 0;
      step_count_inc();
    }
    if (count_down) {
      count_down--;
      if (count_down == 0) {
        const bool activate = load_sound;
        if (activate) {
          MDSeqTrack::load_machine_cache |= ((uint32_t) 0b1111 << 16);
        }
        reset();
        mod12_counter = 0;
        return activate;
      }
    }
    return false;
  }
};
#endif /* MDFXSEQTRACK_H__ */
