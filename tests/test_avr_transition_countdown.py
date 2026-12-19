"""Inject an interrupt after reading the AVR transition clock."""
from pathlib import Path
import unittest
from target_fixture import run_fixture

ROOT = Path(__file__).resolve().parents[1] / 'src/mcl'


def source():
    grid = (ROOT / 'MCL/GridTrack.cpp').read_text()
    start = grid.index('void GridTrack::transition_load(')
    method = grid[start:grid.index('\n}', start) + 2]
    return r'''
#include <stdint.h>
#include <avr/io.h>
using GridSlot = uint8_t;
struct SeqTrack { volatile uint8_t count_down; };
struct GridTrack {
    void transition_load(uint8_t, SeqTrack *, GridSlot);
};
struct {
    uint16_t next_transition;
    uint8_t transition_offsets[16];
} mcl_actions;

static SeqTrack tracks[16];
static bool locked, pending;
static uint8_t reads, interrupt_at;
static void tick();
struct {
    volatile uint32_t div192th_counter;
    uint32_t clock_diff_div192(uint32_t now, uint32_t target) {
        if (++reads == interrupt_at) {
            if (locked) pending = true;
            else tick();
        }
        return (target < now ? 65536UL * 12 : 0) + target - now;
    }
} MidiClock;
static void tick() {
    ++MidiClock.div192th_counter;
    for (auto &t : tracks) if (t.count_down) --t.count_down;
}
#define USE_LOCK() bool previous
#define SET_LOCK() do { previous=locked; locked=true; } while (0)
#define CLEAR_LOCK() do { locked=previous; if (!locked && pending) { pending=false; tick(); } } while (0)
''' + method + r'''
static bool check() {
    GridTrack grid;
    for (uint8_t pass=0; pass<2; ++pass) {
      mcl_actions.next_transition=pass ? 0 : 32;
      const uint32_t start=(pass ? 0x10000UL : 32UL) * 12u - 9u;
      for (interrupt_at=1; interrupt_at<=16; ++interrupt_at) {
        reads=0;
        MidiClock.div192th_counter=start;
        for (auto &t : tracks) t.count_down=0;
        for (uint8_t i=0; i<16; ++i) grid.transition_load(i, &tracks[i], i);
        if (locked || pending || MidiClock.div192th_counter!=start+1) return false;
        for (auto &t : tracks) if (t.count_down!=7) return false;
      }
    }
    return true;
}
int main() {
    UBRR0=103;
    UCSR0B=1<<TXEN0;
    UCSR0C=(1<<UCSZ01)|(1<<UCSZ00);
    const char* p=check()?"PASS\n":"FAIL\n";
    while(*p){while(!(UCSR0A & (1<<UDRE0))) {} UDR0=*p++;}
    for(;;){}
}
'''


class AVRCountdownTests(unittest.TestCase):
    def test_tick_between_read_and_store(self):
        self.assertIn('PASS', run_fixture(source(), avr=True))


if __name__ == '__main__':
    unittest.main()
