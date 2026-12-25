// Records what a listener would hear and compares it with the decoded song
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "nds.h"
#include "../../source/audio.h"

uint32_t now = 0xFFF00000;          // so that the clock wraps during the test
static const int16_t *chan[2];
static uint32_t len[2], at[2], step, part;
static int16_t *heard, *song;
static int n_heard, n_song;

int soundPlaySampleChannel(int ch, const void *d, int f, uint32_t size, uint16_t freq,
                           uint8_t v, uint8_t p, bool l, uint16_t la)
{
    chan[ch] = d; len[ch] = size / 2; at[ch] = 0; part = 0;
    step = 2 * (0x1000000 / freq);
    return ch;
}
void soundKill(int ch) { chan[ch] = NULL; }

static void wait_us(int us)
{
    uint32_t t = us * 33.513982;
    now += t;
    if (!chan[0]) return;
    for (part += t; part >= step; part -= step) {
        for (int c = 0; c < 2; c++) heard[n_heard * 2 + c] = chan[c][at[c]++ % len[c]];
        n_heard++;
    }
}
static void frames(int n) { while (n--) { for (int i = 0; i < 3; i++) audio_pump(1); wait_us(16715); } }

static int fail(const char *what, int i) { printf("FAIL sound: %s at %d\n", what, i); return 1; }

int main(int argc, char **argv)
{
    static int16_t pcm[DEC_MAX * 2];
    DecInfo in;
    song = malloc(100 << 20); heard = malloc(100 << 20);
    if (!dec_open(argv[1], &in)) return fail("open", 0);
    for (int n; (n = dec_read(pcm)) >= 0; n_song += n) memcpy(song + n_song * 2, pcm, n * 4);

    audio_init();
    srand(3);
    audio_open(argv[1], &in);
    audio_play();
    int paused = 0;
    while (!audio_finished()) {      // pause at odd moments, and stall for up to 1.5 s
        frames(1 + rand() % 60);
        if (rand() % 3 == 0) { audio_pause(); wait_us(rand() % 3000000); audio_pump(3); audio_play(); paused++; }
        if (rand() % 4 == 0 && audio_buffered()) wait_us(rand() % 1500000);
        if (n_heard >= n_song) continue;
        int off = (int)audio_pos_ms() - (int)((int64_t)n_heard * 1000 / in.rate);
        if (abs(off) > 5 + paused) return fail("clock is off", off);
    }
    if (n_heard < n_song) return fail("ended early", n_heard);
    for (int i = 0; i < n_song * 2; i++) if (heard[i] != song[i]) return fail("wrong sample", i / 2);
    for (int i = n_song * 2; i < n_heard * 2; i++) if (heard[i]) return fail("noise after the end", i / 2);

    // A stall longer than the buffer repeats a little, but must recover
    audio_open(argv[1], &in); audio_play(); frames(120);
    wait_us(5000000); frames(60);
    if (!audio_playing() || !audio_buffered()) { frames(60); if (!audio_buffered()) return fail("no recovery", 0); }
    // Seeking to the end finishes; seeking back starts again
    audio_seek(in.length_ms); frames(60);
    if (!audio_finished()) return fail("seek to end", audio_pos_ms());
    audio_seek(0); frames(10);
    if (audio_finished() || audio_pos_ms() > 300) return fail("restart", audio_pos_ms());
    printf("ok   sound: %d samples exact through %d pauses\n", n_song, paused);
    return 0;
}
