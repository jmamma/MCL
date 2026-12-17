"""Exercise the actual AVR assignment guard with a stepping and stopped timer."""
from pathlib import Path
import unittest
from target_fixture import run_fixture


def source():
    src = (Path(__file__).resolve().parents[1] /
           'src/mcl/Drivers/MD/GridTracks/MDTrack.cpp').read_text()
    body = src.split('bool MDTrack::transition_cache(', 1)[1]
    guard = body[body.index('#ifdef __AVR__'):body.index('  MD.sendMachineCache(')]
    return r'''
#include <stdint.h>
#include <avr/io.h>
struct MDSeqTrack {
    static uint16_t md_trig_mask;
};
uint16_t MDSeqTrack::md_trig_mask;
struct Timer {
    uint8_t time, increment;
    unsigned reads;
    operator uint8_t() {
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
} MidiClock;
void send() {
''' + guard + r'''
}
static unsigned run(uint8_t t, uint8_t inc, unsigned trig, uint8_t state) {
    MidiClock = {state, 52, {t,inc,0}};
    MDSeqTrack::md_trig_mask = trig;
    send();
    return MidiClock.div192th_countdown.reads;
}
int main() {
    bool passed = run(37,1,1,2)==1 && run(38,1,1,2)==21 &&
                  run(52,1,1,2)==7 && run(58,1,1,2)==1 &&
                  run(51,0,1,2)==8192 && run(51,0,0,2)==0 &&
                  run(51,0,1,0)==0;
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
