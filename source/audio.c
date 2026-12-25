// Two looping hardware channels, left and right, each read a big ring buffer.
// audio_pump keeps the ring filled ahead of the point being played.
#include <string.h>
#include <nds.h>
#include "audio.h"

#define GUARD 1024           // stay this far behind the play point when filling
#define TAIL 65536           // silence after a song, so the ring can't replay old sound
#define PREFILL 8192

#define RING 131072u         // samples per channel, a power of two; 3 seconds at 44.1 kHz

static int16_t ring[2][RING] __attribute__((aligned(32)));
static int16_t tmp[DEC_MAX * 2] __attribute__((aligned(32)));

static DecInfo inf;
static bool is_open, want, running, ended;
static uint32_t period;      // timer ticks per sample
static uint32_t last_tick, rest;
static uint32_t base_ms;     // song time where the counts below began
static uint32_t played, written, song_end, tail;

// The two timers can't be read at once, so check that the top half held still
static uint32_t ticks(void)
{
    uint32_t hi, lo, hi2 = TIMER_DATA(1);
    do { hi = hi2; lo = TIMER_DATA(0); hi2 = TIMER_DATA(1); } while (hi != hi2);
    return hi << 16 | lo;
}

static void update(void)
{
    if (!running) return;
    uint32_t t = ticks();
    rest += t - last_tick;
    last_tick = t;
    played += rest / period;
    rest %= period;
}

static void put(const int16_t *src, int n)
{
    while (n > 0) {
        uint32_t o = written & (RING - 1);
        int c = n < (int)(RING - o) ? n : (int)(RING - o);
        int16_t *l = ring[0] + o, *r = ring[1] + o;
        if (src) for (int i = 0; i < c; i++) { l[i] = *src++; r[i] = *src++; }
        else { memset(l, 0, c * 2); memset(r, 0, c * 2); }
        DC_FlushRange(l, c * 2);
        DC_FlushRange(r, c * 2);
        written += c; n -= c;
    }
}

static void channels_off(void)
{
    if (!running) return;
    update();
    soundKill(0);
    soundKill(1);
    running = false;
}

static void flip(int16_t *p, int a, int b)
{
    for (b--; a < b; a++, b--) { int16_t t = p[a]; p[a] = p[b]; p[b] = t; }
}

static void channels_on(void)
{
    // The hardware always starts at the front of the ring: turn the ring to suit
    int o = played & (RING - 1);
    if (o) for (int c = 0; c < 2; c++) {
        flip(ring[c], 0, o);
        flip(ring[c], o, RING);
        flip(ring[c], 0, RING);
        DC_FlushRange(ring[c], RING * 2);
    }
    base_ms += (uint64_t)played * 1000 / inf.rate;
    written -= played;
    song_end -= played;
    played = rest = 0;
    soundPlaySampleChannel(0, ring[0], SoundFormat_16Bit, RING * 2, inf.rate, 127, 0, true, 0);
    soundPlaySampleChannel(1, ring[1], SoundFormat_16Bit, RING * 2, inf.rate, 127, 127, true, 0);
    last_tick = ticks();
    running = true;
}

static void restart_at(uint32_t ms)
{
    channels_off();
    base_ms = ms;
    played = written = song_end = tail = rest = 0;
    ended = false;
}

void audio_init(void)
{
    if (isDSiMode()) soundExtSetFrequency(47);   // the DSi can mix at 47 kHz, not just 32
    soundEnable();
    cpuStartTiming(0);
}

bool audio_open(const char *path, DecInfo *info)
{
    audio_stop();
    if (!dec_open(path, &inf)) return false;
    *info = inf;
    // The sound chip counts at half the speed of the timers
    period = 2 * (0x1000000 / inf.rate);
    restart_at(0);
    is_open = true;
    return true;
}

void audio_stop(void)
{
    channels_off();
    dec_close();
    is_open = want = false;
}

void audio_play(void) { if (is_open) want = true; }
void audio_pause(void) { want = false; channels_off(); }
bool audio_playing(void) { return want; }

bool audio_finished(void)
{
    update();
    return is_open && ended && (int32_t)(played - song_end) >= 0;
}

void audio_seek(uint32_t ms)
{
    if (is_open) restart_at(dec_seek(ms));
}

uint32_t audio_pos_ms(void)
{
    if (!is_open) return 0;
    update();
    uint32_t ms = base_ms + (uint64_t)played * 1000 / inf.rate;
    return ms < inf.length_ms ? ms : inf.length_ms;
}

bool audio_buffered(void)
{
    update();
    return !want || (ended && tail >= TAIL) || (int32_t)(written - played) > (int32_t)(RING * 3 / 4);
}

void audio_pump(int max_frames)
{
    if (!is_open) return;
    update();
    if (running && (int32_t)(written - played) < 64 && !(ended && tail >= TAIL)) {
        // Fell behind: stop, rather than repeat old sound, and refill
        channels_off();
        written = played;
        if (ended) song_end = played;
    }
    while (max_frames-- > 0) {
        update();
        if (written - played > RING - GUARD - DEC_MAX) break;
        if (ended) {
            if (tail >= TAIL) break;
            put(NULL, DEC_MAX);
            tail += DEC_MAX;
            continue;
        }
        int n = dec_read(tmp);
        if (n > 0) put(tmp, n);
        else if (n < 0) { ended = true; song_end = written; }
    }
    if (want && !running && (ended || written - played >= PREFILL)) channels_on();
}
