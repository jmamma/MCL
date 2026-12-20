#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#if defined(__AVR__)
#include <avr/io.h>
#endif

static unsigned lock_depth;
static bool torn_read;
#define LOCK() ++lock_depth
#define CLEAR_LOCK() --lock_depth
// On an 8-bit AVR an interrupt can split either multi-byte counter read.
template<class T> struct ClockValue {
    T tick;
    void operator=(T value) { tick = value; }
    operator T() const {
        if (!lock_depth) torn_read = true;
        return tick;
    }
};
#define DEBUG_PRINT(...)
#define DEBUG_PRINTLN(...)
#define MCL_GRID_IO_PANEL 1
using GridSlot = uint8_t;
using GridRow = uint8_t;
constexpr unsigned NUM_SLOTS = 4;
enum { LOAD_MANUAL=1, LOAD_AUTO, LOAD_QUEUE, SLOT_OFFSET_LOAD=253,
       SLOT_PENDING=254, SLOT_DISABLED=255, QUANT_LEN=255 };

static void report(const char* msg) {
#if defined(__AVR__)
    while (*msg) {
        while (!(UCSR0A & (1 << UDRE0))) {}
        UDR0 = *msg++;
    }
#else
    puts(msg);
#endif
}

struct MidiClockClass {
    ClockValue<uint16_t> div16th_counter;
    ClockValue<uint32_t> div32th_counter, div192th_counter;
    uint32_t div16th_to_div192(uint16_t value) { return uint32_t(value) * 12u; }
    uint32_t clock_diff_div192(uint32_t old_clock, uint32_t new_clock);
    uint8_t div192th_ticks_per_16th() { return 12; }
    bool clock_less_than(uint16_t, uint16_t);
} MidiClock;
struct Track {
    uint8_t step_count, mod12_counter, speed, length;
    unsigned multiplier = 12;
    unsigned get_speed_multiplier_int() { return multiplier; }
} track;
struct GridDeviceTrack { Track* seq_track; } device{&track};
struct Link {
    uint8_t length, loops, row;
    void set_speed(uint8_t) {}
};
struct GridPage {
    uint8_t active_slots[NUM_SLOTS];
    void set_slot_pending(uint8_t n, uint8_t state) { active_slots[n] = state; }
} grid_page;
struct GridTask {
    GridRow next_active_row;
    bool chain_behaviour;
    unsigned updates;
    void row_update() { ++updates; }
} grid_task;

struct MCLActions {
    static constexpr uint8_t NO_TRANSITION = 0x80;
    bool transition_pending;
    Link links[NUM_SLOTS];
    struct { uint8_t mode; } chains[NUM_SLOTS];
    uint16_t next_transition, next_transitions[NUM_SLOTS], div192th_total_latency;
    uint8_t transition_level[NUM_SLOTS], transition_offsets[NUM_SLOTS];
    uint8_t nearest_bar, nearest_beat, quant;
    unsigned visits;
    uint8_t get_quant() { return quant; }
    void collect_tracks(uint8_t*, GridRow*, GridSlot) {}
    uint16_t latency = 6;
    void calc_latency() { div192th_total_latency = latency; }
    bool hold_outin(GridSlot) { return false; }
    GridDeviceTrack* get_grid_dev_track(GridSlot) {
        if (++visits > 32) {
            report("FAIL: scheduler kept retrying a different column's deadline\n");
            exit(1);
        }
        return &device;
    }
    void set_pending_load(GridSlot, GridRow, uint16_t);
    void calc_next_slot_transition(GridSlot, bool, bool);
    void calc_next_transition();
    void manual_transition(uint8_t*, GridRow*, GridSlot);
};
// METHODS

static bool check(uint8_t quant, uint16_t now, uint8_t length, uint8_t step) {
    MCLActions a{};
    a.quant = quant;
    grid_task.updates = 0;
    MidiClock.div16th_counter = now;
    MidiClock.div32th_counter = uint32_t(now) * 2 + 1;
    MidiClock.div192th_counter = (uint32_t(now) * 2 + 1) * 6u;
    track.length = length;
    track.step_count = step;
    // Column 0 is already committed to the imminent boundary. Tapping
    // other columns must return without waiting for the clock to move.
    grid_page.active_slots[0] = SLOT_PENDING;
    a.links[0].loops = 1;
    a.next_transition = a.next_transitions[0] = now + 1;
    for (unsigned i = 0; i < 200; ++i) {
        uint8_t selected[NUM_SLOTS]{};
        GridRow rows[NUM_SLOTS]{};
        const uint8_t n = 1 + i % 3;
        selected[n] = 1;
        rows[n] = i % 16;
        a.visits = 0;
        a.manual_transition(selected, rows, 255);
        if (a.next_transition != now + 1 || a.next_transitions[0] != now + 1 ||
            a.next_transitions[n] != now + 1 + length || a.links[n].row != rows[n] ||
            grid_task.updates != i + 1) return false;
    }
    return true;
}
static bool rollover(uint8_t quant, uint16_t now, uint16_t expected, uint8_t length = 16) {
    MCLActions a{};
    a.quant = quant;
    MidiClock.div16th_counter = now;
    MidiClock.div32th_counter = uint32_t(now) * 2 + 1;
    MidiClock.div192th_counter = (uint32_t(now) * 2 + 1) * 6u;
    track.length = length;
    track.step_count = now % length;
    uint8_t selected[NUM_SLOTS]{1};
    GridRow rows[NUM_SLOTS]{3};
    a.manual_transition(selected, rows, 255);
    return a.transition_pending && a.next_transitions[0] == expected && a.next_transition == expected;
}
static bool last_position() {
    MCLActions a{};
    a.quant = QUANT_LEN;
    MidiClock.div16th_counter = 65534u;
    MidiClock.div32th_counter = 131069u;
    MidiClock.div192th_counter = (131069u) * 6u;
    a.links[0].loops = a.links[1].loops = 1;
    a.next_transitions[0] = UINT16_MAX;
    a.next_transitions[1] = 0;
    grid_page.active_slots[0] = grid_page.active_slots[1] = SLOT_PENDING;
    a.calc_next_transition();
    if (!a.transition_pending || a.next_transition != UINT16_MAX) return false;
    // A request with no selected tracks cannot move another column.
    uint8_t empty[NUM_SLOTS]{};
    GridRow rows[NUM_SLOTS]{};
    a.manual_transition(empty, rows, 255);
    if (!a.transition_pending || a.next_transition != UINT16_MAX) return false;
    a.chains[0].mode = LOAD_MANUAL;
    a.calc_next_slot_transition(0, false, false);
    a.calc_next_transition();
    if (!a.transition_pending || a.next_transition != 0) return false;
    a.chains[1].mode = LOAD_MANUAL;
    a.calc_next_slot_transition(1, false, false);
    a.calc_next_transition();
    return !a.transition_pending;
}

static bool fractional_carry() {
    MCLActions a{};
    a.quant = QUANT_LEN;
    MidiClock.div16th_counter = 48u;
    MidiClock.div32th_counter = 96u;
    MidiClock.div192th_counter = (96u) * 6u;
    grid_page.active_slots[0] = SLOT_PENDING;
    track.length = 15;
    track.step_count = 0;
    track.multiplier = 18;
    uint8_t selected[NUM_SLOTS]{1};
    GridRow rows[NUM_SLOTS]{2};
    a.manual_transition(selected, rows, 255);
    if (a.next_transition != 70 || a.transition_offsets[0] != 6) return false;
    a.chains[0].mode = LOAD_MANUAL;
    a.calc_next_slot_transition(0, false, false);
    a.calc_next_transition();
    if (a.transition_pending) return false;
    MidiClock.div16th_counter = 96u;
    MidiClock.div32th_counter = 192u;
    MidiClock.div192th_counter = (192u) * 6u;
    a.manual_transition(selected, rows, 255);
    return a.next_transition == 119 && !a.transition_offsets[0];
}

static bool deadline_ticks() {
#if defined(__AVR__)
    for (uint8_t left = 1; left <= 13; ++left) {
        MCLActions a{};
        a.quant = 16;
        a.latency = 7;
        const uint32_t now = 48u * 12u - left;
        MidiClock.div16th_counter = now / 12u;
        MidiClock.div32th_counter = now / 6u;
        MidiClock.div192th_counter = now;
        uint8_t selected[NUM_SLOTS]{1};
        GridRow rows[NUM_SLOTS]{2};
        a.manual_transition(selected, rows, 255);
        if (a.next_transition != (left > 7 ? 48 : 64)) return false;
    }
#endif
    return true;
}

int main() {
#if defined(__AVR__)
    UBRR0 = 103;
    UCSR0B = 1 << TXEN0;
    UCSR0C = (1 << UCSZ01) | (1 << UCSZ00);
#endif
    const bool ok = check(QUANT_LEN, 15, 16, 15) && check(16, 15, 16, 15) &&
                    check(QUANT_LEN, 269, 15, 14) &&
                    rollover(16, 65528u, 0) && rollover(QUANT_LEN, 65528u, 0) &&
                    rollover(16, 65535u, 16) && rollover(QUANT_LEN, 65535u, 16) &&
                    rollover(QUANT_LEN, 65520u, 65535u, 15) && last_position() &&
                    fractional_carry() && deadline_ticks() && !torn_read && !lock_depth;
    report(ok ? "PASS\n" : "FAIL: incorrect transition or redundant feedback\n");
#if defined(__AVR__)
    for (;;) {}
#else
    return ok ? 0 : 1;
#endif
}
