
/* Copyright (c) 2009 - http://ruinwesen.com/ */

#include "MidiClock.h"
#include "MidiUartParent.h"
#include "helpers.h"
#include "midi-common.h"
#include "global.h"

// #include "MidiUart.h"

// #define DEBUG_MIDI_CLOCK 0

// MidiClock is the only instance and starts zeroed in .bss, so the
// constructor sets only what init() and the defaults make non-zero (state
// PAUSED, mode OFF and the null forward pointers are zero already). init()
// still resets every field at runtime.
MidiClockClass::MidiClockClass() {
  counter = 10000;
  div192th_counter_last = -1;
  div96th_counter_last = -1;
  clock_last_time = read_clock();
  bar_counter = 1;
  beat_counter = 1;
  step_counter = 1;
#if !defined(__AVR__)
  div192_time = 1;
#endif
  clearLed();
  uart_clock_recv = &MidiUart;
  uart_transport_recv1 = &MidiUart;

  setTempo(120);
  useImmediateClock = true;
}
// global uint_32 mcl_16counter;
// Out of line: inlined into its callers (rx_isr among them) it costs more.
__attribute__((noinline)) void MidiClockClass::init() {
  state = PAUSED;
  counter = 10000;
  rx_clock = rx_last_clock = 0;
  div192th_counter_last = -1;
  div192th_counter = 0;
  div96th_counter_last = -1;
  div96th_counter = 0;
  div32th_counter = 0;
  div16th_counter = 0;
  clock_last_time = read_clock();
  mod12_counter = 0;
  mod6_counter = inmod6_counter = 0;
  bar_counter = 1;
  beat_counter = 1;
  step_counter = 1;
  isInit = false;
#if !defined(__AVR__)
  interp_budget = 0;
  div192th_countdown = 0;
  if (div192_time == 0) {
    div192_time = 1;
  }
#endif
  clearLed();
}

uint32_t MidiClockClass::clock_diff_div192(uint32_t old_clock,
                                           uint32_t new_clock) {
  if (new_clock >= old_clock)
    return new_clock - old_clock;
  else
    return new_clock +
           ((0x10000UL * (uint32_t)div192th_ticks_per_16th()) - old_clock);
}

#if defined(__AVR__)
__attribute__((noinline))
#endif
bool MidiClockClass::clock_less_than(uint16_t a, uint16_t b) {
  // Compare distances from the same tick, including across rollover.
  LOCK();
  const uint16_t now = MidiClock.div16th_counter;
  CLEAR_LOCK();
  return uint16_t(a - now) < uint16_t(b - now);
}

bool MidiClockClass::clock_less_than(uint32_t a, uint32_t b) {
  uint32_t a_new = a;
  if (a < MidiClock.div32th_counter) {
    a_new += 0x20000UL;
  }
  uint32_t b_new = b;
  if (b < MidiClock.div32th_counter) {
    b_new += 0x20000UL;
  }
  return a_new < b_new;
}

void MidiClockClass::handleMidiStart() {
  onMidiStartCallbacks.call(div96th_counter);
}

void MidiClockClass::handleMidiStop() {

  onMidiStopCallbacks.call(div96th_counter);
}

void MidiClockClass::handleMidiContinue() {

  onMidiContinueCallbacks.call(div96th_counter);
}

void MidiClockClass::start() {
  if (mode == INTERNAL_MIDI) {
    init();
    state = STARTED;

    if (uart_transport_forward1) {
      uart_transport_forward1->sendRealtime(MIDI_START);
    }
    if (uart_transport_forward2) {
      uart_transport_forward2->sendRealtime(MIDI_START);
    }
    if (uart_transport_forward3) {
      uart_transport_forward3->sendRealtime(MIDI_START);
    }
#ifdef PLATFORM_TBD
    if (uart_transport_forward4) {
      uart_transport_forward4->sendRealtime(MIDI_START);
    }
#endif
  }
}

void MidiClockClass::stop() {
  clearLed();
  if (mode == INTERNAL_MIDI) {
    state = PAUSED;
    if (uart_transport_forward1) {
      uart_transport_forward1->sendRealtime(MIDI_STOP);
    }
    if (uart_transport_forward2) {
      uart_transport_forward2->sendRealtime(MIDI_STOP);
    }
    if (uart_transport_forward3) {
      uart_transport_forward3->sendRealtime(MIDI_STOP);
    }
#ifdef PLATFORM_TBD
    if (uart_transport_forward4) {
      uart_transport_forward4->sendRealtime(MIDI_STOP);
    }
#endif
  }
}

void MidiClockClass::pause() {
  if (mode == INTERNAL_MIDI) {
    if (state == PAUSED) {
    if (uart_transport_forward1) {
      uart_transport_forward1->sendRealtime(MIDI_CONTINUE);
    }
    if (uart_transport_forward2) {
      uart_transport_forward2->sendRealtime(MIDI_CONTINUE);
    }
    if (uart_transport_forward3) {
      uart_transport_forward3->sendRealtime(MIDI_CONTINUE);
    }
#ifdef PLATFORM_TBD
    if (uart_transport_forward4) {
      uart_transport_forward4->sendRealtime(MIDI_CONTINUE);
    }
#endif
    } else {
      stop();
    }
  }
}

void MidiClockClass::setTempo(float _tempo) {
  USE_LOCK();
  SET_LOCK();
  if (_tempo < 1.0f) {
    _tempo = 1.0f;
  }
  tempo = _tempo;
  //  interval = 62500 / (tempo * 24 / 60);
  interval = (uint32_t)(156250.0f / tempo) - 16;
#ifdef PLATFORM_TBD
  internal_clock_step = (uint32_t)(_tempo * 24.0f + 0.5f);
  updateInternalClockInterval();
#endif
  CLEAR_LOCK();
}

bool MidiClockClass::getBlinkHint(bool onbeat) {
  if (state != STARTED)
    return false;
  if (onbeat)
    return (step_counter == 1 || step_counter == 2);
  else
    return (step_counter == 2 || step_counter == 3);
}

void MidiClockClass::handleSongPositionPtr(uint8_t *msg) {
  /*
      if (mode == EXTERNAL || mode == EXTERNAL_UART2) {
                  uint16_t ptr = (msg[1] & 0x7F) | ((msg[2] & 0x7F) << 7);
                  setSongPositionPtr(ptr);
          }
  */
}

void MidiClockClass::setSongPositionPtr(uint16_t pos) {
  /*
      if (transmit) {
                  uint8_t msg[3] = { MIDI_SONG_POSITION_PTR, 0, 0 };
                  msg[1] = pos & 0x7F;
                  msg[2] = (pos >> 7) & 0x7F;
                  MidiUart.sendRealtime(msg, 3);
          }

          USE_LOCK();
          SET_LOCK();
          outdiv96th_counter = div96th_counter = indiv96th_counter = pos * 6;
          div32th_counter = indiv32th_counter = pos * 2;
          div16th_counter = indiv16th_counter = pos;

          on16Callbacks.call(div16th_counter);
          on32Callbacks.call(div32th_counter);

          mod6_counter = inmod6_counter = 0;
          CLEAR_LOCK();
  */
}

#if !defined(__AVR__)
uint32_t MidiClockClass::host_transport_tick96_to_div192(
    uint32_t host_tick96) const {
  static constexpr uint32_t kHostTicksPer16th = 6u * 16u;
  const uint32_t div16th = host_tick96 / kHostTicksPer16th;
  const uint32_t host_subtick = host_tick96 % kHostTicksPer16th;
  uint32_t ticks_per_16th = div192th_ticks_per_16th();
  if (ticks_per_16th == 0) {
    ticks_per_16th = 12;
  }
  return div16th * ticks_per_16th +
         (host_subtick * ticks_per_16th) / kHostTicksPer16th;
}

void MidiClockClass::set_transport_position(uint32_t host_tick96) {
  static constexpr uint32_t kHostTicksPer16th = 6u * 16u;
  const uint32_t div16th = host_tick96 / kHostTicksPer16th;
  const uint32_t host_subtick = host_tick96 % kHostTicksPer16th;
  const uint32_t div192 = host_transport_tick96_to_div192(host_tick96);
  uint32_t ticks_per_16th = div192th_ticks_per_16th();
  if (ticks_per_16th == 0) {
    ticks_per_16th = 12;
  }
  uint8_t interpolation = clock_interpolation;
  if (interpolation == 0) {
    interpolation = 2;
  }

  div192th_counter = div192;
  div96th_counter = div192 / interpolation;
  div32th_counter = div16th * 2u +
                    ((host_subtick >= (kHostTicksPer16th / 2u)) ? 1u : 0u);
  div16th_counter = (uint16_t)div16th;
  mod6_counter = (uint8_t)(div96th_counter % 6u);
  inmod6_counter = mod6_counter;
  mod12_counter = (uint8_t)(div192 % ticks_per_16th);
  step_counter = (uint8_t)((div16th % 4u) + 1u);
  beat_counter = (uint8_t)(((div16th / 4u) % 4u) + 1u);
  bar_counter = (uint8_t)(((div16th / 16u) % 100u) + 1u);
  div192th_counter_last = div192 == 0 ? (uint32_t)-1 : div192 - 1u;
  div96th_counter_last =
      div96th_counter == 0 ? (uint32_t)-1 : div96th_counter - 1u;
  interp_budget = 0;
  div192th_countdown = 0;
  reset_clock_phase = true;
}
#endif

void MidiClockClass::updateClockInterval() {
  if (useImmediateClock)
    return;
  /*
  USE_LOCK();

  if (state == STARTED) {

          SET_LOCK();
          uint16_t _interval = interval;
          uint16_t _rx_clock = rx_clock;
          uint16_t _rx_last_clock = rx_last_clock;
          CLEAR_LOCK();

          uint16_t diff_rx = midi_clock_diff(_rx_last_clock, _rx_clock);

          if (diff_rx < 0x80)
                  diff_rx = 0x80;


          uint16_t new_interval = 0;

#ifdef DEBUG_MIDI_CLOCK
          //    GUI.setLine(GUI.LINE2);
          //    GUI.put_value16(1, diff_rx);
          //    GUI.put_value16(2, _interval);
#endif

          if (!isInit) {
                  new_interval = diff_rx;
                  isInit = true;
          } else {
                  uint32_t bla =
                  (((uint32_t)_interval * (uint32_t)pll_x) +
                   (uint32_t)(256 - pll_x) * (uint32_t)diff_rx);
                  //      uint8_t rem = bla & 0xFF;
                  if (bla > 0xffff) {
                          // XXX stop
                          // clock weg
                  }
                  bla >>= 8;
                  new_interval = bla;
                  //  if (rem > 190) // omg voodoo to correct discarded
precision induced drift
                  //	new_interval++;
          }

          if (new_interval > 0x4FFF) {
                  new_interval = 0x4FFF;
          } else if (new_interval < 0x80) {
                  new_interval = 0x80;
          }


          SET_LOCK();
          interval = new_interval;
          CLEAR_LOCK();
  }
*/
}
void MidiClockClass::handleTimerInt() {
  if (useImmediateClock)
    return;
  /*
          //  setLed2();

          static bool inIRQ = false;

          //  sei();
  #ifdef HOST_MIDIDUINO
          // on the host, always trigger
          counter = 0;
  #endif

          if (counter == 0) {
                  counter = interval;

  #ifndef HOST_MIDIDUINO
                  sei();
  #endif

                  if (inIRQ) {
                          //      setLed2();
                          return;
                  } else {
                          //      clearLed2();
                          inIRQ = true;
                  }

                  incrementCounters();

          if (state == STARTED) {
                          if (transmit) {
                                  int len = (div96th_counter -
  outdiv96th_counter); for (int i = 0; i < len; i++) {
                                          MidiUart.putc_immediate(MIDI_CLOCK);
                                          outdiv96th_counter++;
                                  }
                          }

                          if (mode == EXTERNAL_MIDI || mode == EXTERNAL_UART2) {
                                  if ((div96th_counter < indiv96th_counter) ||
                                          (div96th_counter > (indiv96th_counter
  + 1))) { div96th_counter = indiv96th_counter; div32th_counter =
  indiv32th_counter; div16th_counter = indiv16th_counter; mod6_counter =
  inmod6_counter;
                                  }
                          }

                          callCallbacks();

                          inIRQ = false;
                  }
          } else {
                  counter--;
          }
  */
}

MidiClockClass MidiClock;
