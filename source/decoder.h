// Turns an MP3 or WAV file into 16-bit stereo sound. Knows nothing about the DSi.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define DEC_MAX 1152   // most samples per channel that one dec_read returns

typedef struct {
    const char *format;
    int rate, channels, kbps;
    uint32_t length_ms;
} DecInfo;

bool dec_open(const char *path, DecInfo *info);
void dec_close(void);
// Samples per channel written to out (left, right, left...), 0 = nothing yet, -1 = end
int dec_read(int16_t *out);
// Returns where it really landed
uint32_t dec_seek(uint32_t ms);
