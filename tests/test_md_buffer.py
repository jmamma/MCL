"""Run the sequencer buffer handover with busy and idle MIDI ports."""
from pathlib import Path
import unittest
from target_fixture import run_fixture

def source():
    s = (Path(__file__).resolve().parents[1] / "src/mcl/MCL/Sequencer/MCLSeq.cpp").read_text()
    prepare = s[s.index("inline __attribute__((always_inline)) void prepare_tx_buffers"):s.index("// A queued fill")]
    return r'''
#include <stdint.h>
#include <stdio.h>
#ifdef __AVR__
#include <avr/io.h>
#endif
struct Queue {
    unsigned n = 0;
    void init() { n = 0; }
    bool isEmpty_isr() { return n == 0; }
};
struct MidiUartClass {
    bool disabled = false;
    Queue q;
    Queue *txRb = &q;
    Queue *txRb_sidechannel = nullptr;
    void disable_tx_irq() { disabled = true; }
    void enable_tx_irq() { disabled = false; }
} seq_tx1, seq_tx2, seq_tx3, seq_tx4;
''' + prepare + r'''
static bool test() {
    for (unsigned mode=0; mode<4; ++mode) {
        MidiUartClass primary, secondary;
        MidiUartClass *a = nullptr, *b = nullptr;
        bool flip = false, shared = mode==1;
        seq_tx1.q.n = 4;
        seq_tx2.q.n = 0;
        seq_tx3.q.n = 0;
        seq_tx4.q.n = mode==2 ? 1 : 0;
        primary.txRb_sidechannel = &seq_tx1.q;
        prepare_tx_buffers(&primary,&secondary,shared,mode!=3,flip,a,b);
        if (primary.disabled || secondary.disabled) return false;
        if (mode==3) {
            if (seq_tx1.q.n || !flip) return false;
            continue;
        }
        if (mode==2) {
            if (secondary.txRb_sidechannel != &seq_tx4.q || !flip) return false;
            continue;
        }
        if (flip || a!=&seq_tx2 || b!=(shared?&seq_tx2:&seq_tx4)) return false;
        if (primary.txRb_sidechannel != &seq_tx1.q || seq_tx1.q.n!=4) return false;
        a->q.n = 3;
        primary.txRb_sidechannel = nullptr;
        seq_tx1.q.n = 0;
        prepare_tx_buffers(&primary,&secondary,shared,true,flip,a,b);
        if (!flip || a!=&seq_tx1 || primary.txRb_sidechannel!=&seq_tx2.q) return false;
        if (primary.txRb_sidechannel->n!=3 || primary.disabled || secondary.disabled) return false;
    }
    return true;
}
int main() {
    UBRR0=103;
    UCSR0B=1<<TXEN0;
    UCSR0C=(1<<UCSZ01)|(1<<UCSZ00);
    const char* p=test()?"PASS\n":"FAIL\n";
    while(*p){ while(!(UCSR0A & (1<<UDRE0))) {} UDR0=*p++; }
    for(;;){}
}
'''

class BufferTests(unittest.TestCase):
    def test_mega2560(self):
        self.assertIn("PASS", run_fixture(source(), avr=True))

if __name__ == "__main__":
    unittest.main()
