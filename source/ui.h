// Draws both screens into memory. Knows nothing about the DSi, so it also runs on a PC.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "decoder.h"
#include "queue.h"
#include "tags.h"

#define SCR_W 256
#define SCR_H 192
#define ART_SIZE 78

typedef struct {
    uint16_t px[SCR_W * SCR_H] __attribute__((aligned(32)));
    int dirty0, dirty1;      // rows changed since the last copy to the screen
} Screen;
extern Screen ui_top, ui_bottom;

typedef struct {
    Tags tags;
    DecInfo info;
    uint32_t pos_ms;
    bool playing, shuffle, show_list;
    Repeat repeat;
    int song, count;         // song is an index into names
    char **names;
    int sel;                 // highlighted row in the list
    int scroll;              // list position in pixels
    const char *error;       // shown in place of the artist
} UiState;

typedef enum { BTN_LIST, BTN_SHUFFLE, BTN_PREV, BTN_PLAY, BTN_NEXT, BTN_REPEAT, BTN_COUNT, BTN_NONE = -1 } Button;

extern uint16_t ui_art[ART_SIZE * ART_SIZE];
extern bool ui_have_art;
extern uint16_t ui_background[SCR_W * SCR_H];
extern bool ui_have_background;

#define ROW_H 32
#define LIST_H 144           // the list or details area; the buttons are below it

void ui_draw_top(const UiState *s);
void ui_new_title(void);                  // restart the title's scrolling
void ui_tick_top(const UiState *s);       // every frame: progress and long titles
void ui_draw_bottom(const UiState *s, Button pressed);
void ui_message(const char *const *lines);   // NULL-terminated, fills the bottom screen
Button ui_button_at(int x, int y);
int ui_max_scroll(int count);
