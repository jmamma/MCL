"""Interrupt a wrapping MIDI write at the split between its two copies."""
from pathlib import Path
import unittest
from target_fixture import run_fixture

ROOT = Path(__file__).resolve().parents[1]


def source():
    ring = (ROOT / "src/mcl/CommonTools/RingBuffer.h").read_text()
    start = ring.index("    ALWAYS_INLINE() void put_h_isr(const T*")
    end = ring.index("    ALWAYS_INLINE() void put_h_isr(T c)", start)
    return r'''
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#ifdef __AVR__
#include <avr/interrupt.h>
#define LOCK() const uint8_t saved = SREG; cli()
#define CLEAR_LOCK() SREG = saved
#else
#define LOCK()
#define CLEAR_LOCK()
#endif
#define ALWAYS_INLINE() inline

static void memcpy_bank1(void*, const void*, uint16_t);
struct Queue {
    using T = uint8_t;
    uint16_t rd, wr, len;
    uint8_t *buf;
// WRITE
};
static uint8_t storage[3072];
static volatile Queue q{3044, 3053, sizeof(storage), storage};
static bool safe = true;
static void memcpy_bank1(void *dst, const void *src, uint16_t n) {
    if (dst == storage && n == 3) {
        // The UART may finish its previous nine bytes before the writer
        // copies the last three. It must then see an empty queue.
        while (q.rd != q.wr && q.rd < 3053) ++q.rd;
        safe &= q.wr == q.rd && q.wr == 3053;
    }
    memcpy(dst, src, n);
}
int main() {
    uint8_t msg[22];
    for (unsigned i=0; i<sizeof(msg); ++i) msg[i]=i+1;
    q.put_h_isr(msg, sizeof(msg));
    safe &= q.wr == 3 && !memcmp(storage+3053, msg, 19) &&
            !memcmp(storage, msg+19, 3);
    q.rd = q.wr = 3050;
    q.put_h_isr(msg, sizeof(msg));
    safe &= q.wr == 0 && !memcmp(storage+3050, msg, sizeof(msg));
    q.put_h_isr(msg, sizeof(msg));
    safe &= q.wr == 22 && !memcmp(storage, msg, sizeof(msg));
    const char* result = safe ? "PASS\n" : "FAIL\n";
#ifdef __AVR__
    UBRR0 = 103;
    UCSR0B = 1 << TXEN0;
    UCSR0C = (1 << UCSZ01) | (1 << UCSZ00);
    while (*result) {
        while (!(UCSR0A & (1 << UDRE0))) {}
        UDR0 = *result++;
    }
    for (;;) {}
#else
    puts(result);
#endif
}
'''.replace('// WRITE', ring[start:end])


class PublicationTests(unittest.TestCase):
    def test_native(self):
        self.assertIn('PASS', run_fixture(source()))

    def test_avr(self):
        self.assertIn('PASS', run_fixture(source(), avr=True))


if __name__ == '__main__':
    unittest.main()
