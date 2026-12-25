// Stands in for the DSi's sound hardware and clock in tests/host/sound.c
#pragma once
#include <stdbool.h>
#include <stdint.h>
#define SoundFormat_16Bit 1
#define TIMER_DATA(n) (uint16_t)(now >> 16 * (n))
extern uint32_t now;
static inline bool isDSiMode(void) { return true; }
static inline void soundExtSetFrequency(int k) {}
static inline void soundEnable(void) {}
static inline void cpuStartTiming(int t) {}
static inline void DC_FlushRange(const void *p, uint32_t n) {}
int soundPlaySampleChannel(int ch, const void *data, int fmt, uint32_t size, uint16_t freq,
                           uint8_t vol, uint8_t pan, bool loop, uint16_t loop_at);
void soundKill(int ch);
