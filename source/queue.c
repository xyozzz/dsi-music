#include <stdlib.h>
#include "queue.h"

static int *order, count, at;
static bool shuffled;
static uint32_t rng;

static uint32_t rnd(uint32_t n)
{
    rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
    return rng % n;
}

static void swap(int a, int b) { int t = order[a]; order[a] = order[b]; order[b] = t; }

static void mix(int from)
{
    for (int i = count - 1; i > from; i--) swap(i, from + rnd(i - from + 1));
}

bool queue_init(int n, uint32_t seed)
{
    free(order);
    order = malloc(n * sizeof *order);
    if (!order) return false;
    for (int i = 0; i < n; i++) order[i] = i;
    count = n;
    at = 0;
    shuffled = false;
    rng = seed ? seed : 1;
    return true;
}

static int find(int song)
{
    for (int i = 0; i < count; i++) if (order[i] == song) return i;
    return 0;
}

void queue_shuffle(bool on)
{
    int song = order[at];
    shuffled = on;
    if (on) {
        swap(0, at);
        at = 0;
        mix(1);
    } else {
        for (int i = 0; i < count; i++) order[i] = i;
        at = song;
    }
}

bool queue_shuffled(void) { return shuffled; }
int queue_current(void) { return order[at]; }

void queue_pick(int song)
{
    if (!shuffled) { at = song; return; }
    // Start a fresh shuffle from the picked song, so every other song still gets its turn
    at = find(song);
    queue_shuffle(true);
}

int queue_next(bool wrap)
{
    if (at + 1 < count) return order[++at];
    if (!wrap) return -1;
    int last = order[at];
    at = 0;
    if (shuffled) {
        mix(0);
        if (count > 1 && order[0] == last) swap(0, count - 1);   // never twice in a row
    }
    return order[0];
}

int queue_prev(void)
{
    at = at ? at - 1 : count - 1;
    return order[at];
}
