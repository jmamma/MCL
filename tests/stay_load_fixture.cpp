#include <stdint.h>
#include <stdio.h>
#include <string.h>
#ifdef __AVR__
#include <avr/io.h>
#endif
using GridRow = uint8_t;
using GridSlot = uint8_t;
enum { NUM_SLOTS=32, NUM_LINKS=8, GRID_LENGTH=128, LOAD_MANUAL=1, LOAD_AUTO,
       LOAD_QUEUE, GRID_IO_LOAD, LOAD_SAVE_STAY, SLOT_PENDING=254,
       SAVE_SEQ=0, mclstr_save=0, mclstr_groups=0, mclstr_tracks=0, mclstr_save_slots=0 };
// QUEUE
struct { LoadQueue load_queue; } grid_task;
struct { uint8_t io_stay=LOAD_SAVE_STAY, load_mode=LOAD_MANUAL, load_fade=0; } mcl_cfg;
struct { uint8_t state=2; } MidiClock;
struct { void off() {} } key_interface;
struct { void textbox_P(int,int) {} void display() {} } oled_display;
struct { void popup_text_P(int,bool) {} } MD;
struct Actions {
    uint8_t write_original;
    struct { uint8_t row; } links[NUM_SLOTS];
    struct { uint8_t mode; } chains[NUM_SLOTS];
    uint8_t load_fade_dir[NUM_SLOTS];
    void save_tracks(uint8_t, uint8_t*, uint8_t) {}
} mcl_actions;
uint8_t selected;
namespace GridIOPage {
uint8_t offset=255;
void populate_track_select_from_notes(uint8_t* slots) {
    memset(slots, 0, NUM_SLOTS);
    slots[selected] = 1;
}
void track_select_array_from_type_select(uint8_t* slots) { populate_track_select_from_notes(slots); }
}
namespace GridLoadPage { void md_popup_title(uint8_t) {} }
bool io_saved;
void io_clear_selection() {}
void io_read_md_pattern() {}
struct GridPage {
    uint8_t io_mode=GRID_IO_LOAD, row=2, active_slots[NUM_SLOTS]{};
    bool reload_slot_models;
    uint8_t getRow() {return row;}
    void io_end() {}
    void io_action(bool);
} page;
// ACTION
static unsigned loads, tracks;
static void drain() {
    while (!grid_task.load_queue.is_empty()) {
        uint8_t mode, offset, rows[NUM_SLOTS], chosen[NUM_SLOTS];
        grid_task.load_queue.get(mode, offset, rows, chosen);
        ++loads;
        for (unsigned i=0;i<NUM_SLOTS;++i) if (chosen[i]) {
            ++tracks;
            page.active_slots[i]=SLOT_PENDING;
            mcl_actions.links[i].row=rows[i];
            mcl_actions.chains[i].mode=mode;
        }
    }
}
static bool check() {
    grid_task.load_queue.init();
    // Sixteen different trigs released before the next grid task.
    for (selected=0;selected<16;++selected) page.io_action(false);
    drain();
#ifndef __AVR__
    printf("burst: %u loads, %u selected tracks\n",loads,tracks);
#endif
    bool ok=loads==1 && tracks==16;
    // Then keep tapping with a task turn between every release.
    for (unsigned i=0;i<200;++i) {
        selected=i%16;
        page.io_action(false);
        drain();
    }
#ifndef __AVR__
    printf("after repeats: %u loads, %u selected tracks\n",loads,tracks);
#endif
    if (!ok || loads!=1 || tracks!=16) return false;
    // A retrigger is meaningful once the prior load has fired.
    selected=2;
    page.active_slots[2]=page.row;
    page.io_action(false);
    drain();
    if (loads!=2 || tracks!=17) return false;
    // A different row must replace the pending load. Going back before
    // the task runs must not be filtered against the old pending row.
    page.row=3;
    page.io_action(false);
    page.row=2;
    page.io_action(false);
    drain();
    if (loads!=4 || tracks!=19 || mcl_actions.links[2].row!=2) return false;
    // Repeated QUEUE steps are intentional, even for the same column.
    mcl_cfg.load_mode=LOAD_QUEUE;
    page.io_action(false);
    page.io_action(false);
    drain();
    if (loads!=6 || tracks!=21) return false;
    // A full wrapping ring can extend its tail, never an older row.
    mcl_cfg.load_mode=LOAD_MANUAL;
    for (uint8_t i=0;i<NUM_LINKS;++i) {
        page.row=10+i;
        page.io_action(false);
    }
    if (!grid_task.load_queue.full) return false;
    selected=3;
    page.io_action(false);
    drain();
    if (loads!=14 || tracks!=30 || mcl_actions.links[3].row!=17) return false;
    // No merging for destination, fade, or stopped loads.
    for (unsigned k=0;k<3;++k) {
        GridIOPage::offset=k==0?6:255;
        mcl_cfg.load_fade=(k==1);
        MidiClock.state=k==2?0:2;
        page.io_action(false);
        page.io_action(false);
        drain();
    }
    return loads==20 && tracks==36;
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
