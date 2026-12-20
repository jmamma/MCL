#include <stdint.h>
#include <stdio.h>
#ifdef __AVR__
#include <avr/io.h>
#endif
#define ALWAYS_INLINE()
enum { CTR_AL_MODEL = 112 };
struct MidiUartClass {};
struct { bool send_kit_name; char kit_names[1][11]; } grid_task;
static unsigned events, sends, at, names;
static uint32_t mask;
struct {
    struct { uint32_t models[16]; } kit;
    void loadMachinesCache(uint32_t value, MidiUartClass*) {
        ++sends; at = events; mask = value;
    }
    void setKitName(char*, MidiUartClass*) { ++names; }
} MD;
struct MDSeqTrack {
    static uint32_t load_machine_cache;
    static uint16_t md_trig_mask;
    static void pre_seq(MidiUartClass*);
    static void post_seq(MidiUartClass*);
    static void send_cache(MidiUartClass*);
    bool load_sound, mute_state;
    void seq(MidiUartClass*, MidiUartClass*) {
        if (load_sound) {
            load_machine_cache |= 1UL << events;
            load_sound = false;
        }
        ++events;
    }
};
uint32_t MDSeqTrack::load_machine_cache;
uint16_t MDSeqTrack::md_trig_mask;
// CACHE
struct {
    uint8_t num_md_tracks = 16;
    MDSeqTrack md_tracks[16];
    struct { bool mute_state; void seq(MidiUartClass*, MidiUartClass*) {} } md_arp_tracks[16];
    struct {
        uint8_t count_down, mod12_counter;
        bool load_sound;
        volatile bool activation_queued = false;
        void reset() { count_down = 0; load_sound = false; }
        uint8_t get_ticks_per_step() { return 12; }
        void step_count_inc() {}
        // FX
    } mdfx_track;
} self;
static void tick() {
    MidiUartClass *uart = nullptr, *uart2 = nullptr;
    // TICK
}
struct { unsigned state; } MidiClock;
struct {
    bool empty;
    bool is_empty() const { return empty; }
} load_queue;
static unsigned handled;
static void process_queue() {
    auto& mcl_seq = self;
    // CHECK_QUEUE
    ++handled;
    load_queue.empty = true;
}
static bool check() {
    const uint32_t fx = 15UL << 16;
    for (unsigned i=0; i<16; ++i) {
        for (unsigned c=0; c<6; ++c) {
            events = sends = names = 0;
            grid_task.send_kit_name = true;
            MD.kit.models[i] = c==1 ? 120 : c==2 ? 113 : 189;
            self.md_tracks[i].load_sound = c==3 || c==4;
            self.mdfx_track.load_sound = c!=4 && c!=5;
            self.mdfx_track.count_down = 2;
            tick();
            if (self.mdfx_track.count_down!=1 || sends!=(c==3 || c==4)) return false;
            sends = names = events = 0;
            grid_task.send_kit_name = true;
            self.md_tracks[i].load_sound = c==3 || c==4;
            tick();
            const uint32_t expected = (c<4 ? fx : 0) | (c==3 || c==4 ? 1UL<<i : 0);
            if (events!=16 || sends!=bool(expected) || names!=sends) return false;
            if (expected && (mask!=expected || at!=(c==0 ? 0 : 16))) return false;
            if (self.mdfx_track.count_down || self.mdfx_track.mod12_counter ||
                self.mdfx_track.load_sound) return false;
            if (self.mdfx_track.activation_queued != (c == 0)) return false;
            handled = 0;
            load_queue.empty = false;
            MidiClock.state = 2;
            process_queue();
            if (handled != unsigned(c != 0) || load_queue.empty != (c != 0)) return false;
            if (c == 0) {
                MidiClock.state = 0;
                process_queue();
                if (handled != 1 || !load_queue.empty) return false;
                MidiClock.state = 2;
                load_queue.empty = false;
                handled = 0;
            }
            if (MDSeqTrack::load_machine_cache || grid_task.send_kit_name!=(!expected)) return false;
            tick();
            if (sends!=bool(expected) || names!=sends) return false;
            if (self.mdfx_track.activation_queued) return false;
            process_queue();
            process_queue();
            if (!load_queue.empty || handled != 1) return false;
            MD.kit.models[i]=0;
        }
    }
    return true;
}
int main() {
#ifdef __AVR__
    UBRR0=103;
    UCSR0B=1<<TXEN0;
    UCSR0C=(1<<UCSZ01)|(1<<UCSZ00);
    const char* p=check()?"PASS\n":"FAIL\n";
    while(*p){while(!(UCSR0A & (1<<UDRE0))) {} UDR0=*p++;}
    for(;;){}
#else
    puts(check()?"PASS":"FAIL");
#endif
}
