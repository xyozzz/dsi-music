// Fonts and icons, baked as 4-bit transparency by tools/make_assets.py
#pragma once
#include <stdint.h>

typedef struct { uint16_t cp; uint32_t off; uint8_t w, h; int8_t x, y; uint8_t adv; } Glyph;
typedef struct { const Glyph *glyphs; const uint8_t *bits; int count, height; } Font;

extern const Font font_small, font_big, icons;

enum {
    ICON_SONGS, ICON_SHUFFLE, ICON_PREV, ICON_PLAY, ICON_PAUSE, ICON_NEXT,
    ICON_REPEAT, ICON_REPEAT_ONE, ICON_RING, ICON_HEAD, ICON_NOTE,
};
