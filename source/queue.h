// The order songs play in
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum { REPEAT_OFF, REPEAT_ALL, REPEAT_ONE } Repeat;

bool queue_init(int count, uint32_t seed);
void queue_shuffle(bool on);        // keeps the current song
bool queue_shuffled(void);
int queue_current(void);
void queue_pick(int song);
// Move to the next or previous song. -1 = the end was reached; only when wrap is false.
int queue_next(bool wrap);
int queue_prev(void);
