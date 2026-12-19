"""Exercise the actual AVR assignment guard with a stepping and stopped timer."""
from pathlib import Path
import unittest
from target_fixture import run_fixture


def source():
    src = (Path(__file__).resolve().parents[1] /
           'src/mcl/MCL/Grid/MCLActions.cpp').read_text()
    start = src.index('void MCLActions::stage_track(')
    stage = src[start:src.index('\n}', start) + 2]
    return r'''
#include <stdint.h>
#include <avr/io.h>
static bool excluded, polled_locked;
#define LOCK() excluded=true
#define CLEAR_LOCK() excluded=false
struct MDSeqTrack {
    static uint16_t md_trig_mask;
};
uint16_t MDSeqTrack::md_trig_mask;
struct { bool md_trig_playing; } mcl_seq;
struct { bool wide = true; bool x20() {return wide;} } MD;
struct Timer {
    uint8_t time, increment;
    unsigned reads;
    operator uint8_t() {
        if (excluded) polled_locked=true;
        ++reads;
        uint8_t now = time;
        time += increment;
        return now;
    }
};
struct {
    uint8_t state;
    uint16_t div192_time;
    Timer div192th_countdown;
    bool isStarted() { return state == 2; }
} MidiClock;
using GridColumn = uint8_t;
using GridSlot = uint8_t;
enum { MD_TRACK_TYPE = 1, MDFX_TRACK_TYPE = 2 };
struct DeviceTrack {
    uint8_t active;
    unsigned calls;
    void transition_cache(GridColumn index, GridSlot slot) {
        if (index == 3 && slot == 19) ++calls;
    }
};
struct MCLActions {
    static void stage_track(DeviceTrack *, GridColumn, GridSlot);
};
''' + stage + r'''
static unsigned run(uint8_t t, uint8_t inc, unsigned trig, uint8_t state,
                    uint8_t type = MD_TRACK_TYPE) {
    MidiClock = {state, 52, {t,inc,0}};
    MDSeqTrack::md_trig_mask = trig;
    DeviceTrack track{type, 0};
    MCLActions::stage_track(&track, 3, 19);
    return track.calls == 1 ? MidiClock.div192th_countdown.reads : 0xffff;
}
int main() {
    bool passed = run(37,1,1,2)==1 && run(38,1,1,2)==21 &&
                  run(52,1,1,2)==7 && run(58,1,1,2)==1 &&
                  run(51,0,1,2)==8192 && run(51,0,0,2)==1 &&
                  run(51,0,1,0)==0 && run(51,0,1,2,7)==0 &&
                  run(52,1,1,2,MDFX_TRACK_TYPE)==7;
    mcl_seq.md_trig_playing = true;
    passed = passed && run(0, 1, 0, 2)==51 && run(2, 0, 0, 2)==8192;
    MD.wide = false;
    passed = passed && run(2, 0, 0, 2)==1;
    passed = passed && !polled_locked && !excluded;
    UBRR0=103;
    UCSR0B=1<<TXEN0;
    UCSR0C=(1<<UCSZ01)|(1<<UCSZ00);
    const char *p=passed?"PASS\n":"FAIL\n";
    while(*p){while(!(UCSR0A & (1<<UDRE0))) {} UDR0=*p++;}
    for(;;){}
}
'''


class AssignmentTests(unittest.TestCase):
    def test_megacmd(self):
        self.assertIn("PASS", run_fixture(source(), avr=True))


if __name__ == '__main__':
    unittest.main()
