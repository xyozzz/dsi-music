// Plays the decoder's output through the DSi's sound hardware
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "decoder.h"

void audio_init(void);
bool audio_open(const char *path, DecInfo *info);   // ready but paused
void audio_play(void);
void audio_pause(void);
void audio_stop(void);
bool audio_playing(void);
bool audio_finished(void);
void audio_seek(uint32_t ms);
uint32_t audio_pos_ms(void);
void audio_pump(int max_frames);   // call at least every second or so
bool audio_buffered(void);         // enough is ready to go and do something slow
