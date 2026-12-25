// Song details from ID3 tags (MP3) or INFO chunks (WAV), as UTF-8
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    char title[128], artist[128], album[128], genre[48], year[8], track[16];
    // Where the cover picture sits in the file; art_len is 0 if there is none
    uint32_t art_pos, art_len;
    bool art_unsync;   // a zero was inserted after each 0xFF
} Tags;

void tags_read(const char *path, Tags *t);
