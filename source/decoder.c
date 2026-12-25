#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "decoder.h"
#include "helix/mp3dec.h"

#define BUF 16384
#define LOW 2048           // refill below this; one frame is at most 1441 bytes

static int fd = -1;
static DecInfo inf;
static bool is_wav;
static uint32_t data_start, data_end, file_pos;

static HMP3Decoder mp3;
static uint8_t buf[BUF] __attribute__((aligned(4)));
static uint8_t *ptr;
static int left;
static bool have_toc;
static uint8_t toc[100];

static uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

static uint32_t mul_div(uint32_t a, uint32_t b, uint32_t c) { return c ? (uint64_t)a * b / c : 0; }

static void refill(void)
{
    if (left && ptr != buf) memmove(buf, ptr, left);
    ptr = buf;
    uint32_t want = BUF - left;
    if (want > data_end - file_pos) want = data_end - file_pos;
    if (!want) return;
    int got = read(fd, buf + left, want);
    if (got < 0) got = 0;
    left += got;
    file_pos += got;
    if (!got) data_end = file_pos;   // file is shorter than it says
}

static void go_to(uint32_t pos)
{
    lseek(fd, pos, SEEK_SET);
    file_pos = pos;
    left = 0;
    refill();
}

typedef struct { int rate, kbps, channels, samples, bytes; bool v1; } Frame;

static bool parse_frame(const uint8_t *p, Frame *h)
{
    static const uint16_t rates[] = { 44100, 48000, 32000 };
    static const uint16_t kb1[] = { 0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320 };
    static const uint16_t kb2[] = { 0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160 };
    int ver = p[1] >> 3 & 3, br = p[2] >> 4, sr = p[2] >> 2 & 3;
    if (p[0] != 0xFF || (p[1] & 0xE6) != 0xE2 || ver == 1 || !br || br == 15 || sr == 3) return false;
    h->v1 = ver == 3;
    h->rate = rates[sr] >> (ver == 3 ? 0 : ver == 2 ? 1 : 2);
    h->kbps = h->v1 ? kb1[br] : kb2[br];
    h->channels = p[3] >> 6 == 3 ? 1 : 2;
    h->samples = h->v1 ? 1152 : 576;
    h->bytes = h->samples / 8 * h->kbps * 1000 / h->rate + (p[2] >> 1 & 1);
    return true;
}

static bool open_mp3(uint32_t size)
{
    uint8_t h[10];
    uint32_t pos = 0;
    // Skip tags at the front. They can hold megabytes of artwork.
    for (;;) {
        lseek(fd, pos, SEEK_SET);
        if (read(fd, h, 10) != 10) return false;
        if (memcmp(h, "ID3", 3)) break;
        uint32_t n = (h[6] & 127) << 21 | (h[7] & 127) << 14 | (h[8] & 127) << 7 | (h[9] & 127);
        pos += 10 + n + (h[5] & 0x10 ? 10 : 0);
        if (pos >= size) return false;
    }
    data_end = size;
    if (size > pos + 128) {
        lseek(fd, size - 128, SEEK_SET);
        if (read(fd, h, 3) == 3 && !memcmp(h, "TAG", 3)) data_end -= 128;
    }
    go_to(pos);

    // Find two matching frames in a row, so that stray bytes don't pass for one
    Frame a, b;
    for (int tries = 0;; tries++) {
        if (tries > 256 * 1024) return false;
        if (left < 4096) refill();
        if (left < 4) return false;
        if (parse_frame(ptr, &a)) {
            if (left == a.bytes) break;
            if (left >= a.bytes + 4 && parse_frame(ptr + a.bytes, &b) && b.rate == a.rate && b.v1 == a.v1) break;
        }
        ptr++; left--;
    }
    data_start = file_pos - left;
    inf = (DecInfo){ "MP3", a.rate, a.channels, a.kbps, 0 };

    // Variable bitrate files describe themselves in the first frame
    uint32_t frames = 0;
    have_toc = false;
    const uint8_t *x = ptr + 4 + (a.v1 ? (a.channels == 1 ? 17 : 32) : (a.channels == 1 ? 9 : 17));
    if (left >= a.bytes && x + 8 <= ptr + a.bytes && (!memcmp(x, "Xing", 4) || !memcmp(x, "Info", 4))) {
        const uint8_t *end = ptr + a.bytes;   // this frame can be as small as 156 bytes
        uint32_t flags = be32(x + 4);
        x += 8;
        if ((flags & 1) && x + 4 <= end) { frames = be32(x); x += 4; }
        if (flags & 2) x += 4;
        if ((flags & 4) && x + 100 <= end) { memcpy(toc, x, 100); have_toc = true; }
        ptr += a.bytes; left -= a.bytes;
        // Its bitrate says nothing about the song's, so go by the frame after it
        if (left >= 4 && parse_frame(ptr, &b) && b.rate == a.rate) inf.kbps = a.kbps = b.kbps;
    } else if (a.bytes > 60 && !memcmp(ptr + 36, "VBRI", 4)) {
        frames = be32(ptr + 36 + 14);
        ptr += a.bytes; left -= a.bytes;
    }
    uint32_t bytes = data_end - data_start;
    if (frames) {
        inf.length_ms = (uint64_t)frames * a.samples * 1000 / a.rate;
        if (inf.length_ms) inf.kbps = ((uint64_t)bytes * 8 + inf.length_ms / 2) / inf.length_ms;
    } else {
        inf.length_ms = (uint64_t)bytes * 8 / a.kbps;
    }
    mp3 = MP3InitDecoder();
    return mp3 != NULL;
}

static bool open_wav(uint32_t size)
{
    uint8_t h[24];
    uint32_t pos = 12;
    bool fmt = false;
    while (pos + 8 <= size) {
        lseek(fd, pos, SEEK_SET);
        if (read(fd, h, 8) != 8) return false;
        uint32_t n = le32(h + 4);
        if (!memcmp(h, "fmt ", 4)) {
            if (n < 16 || read(fd, h, 16) != 16) return false;
            int kind = h[0] | h[1] << 8, bits = h[14] | h[15] << 8;
            inf = (DecInfo){ "WAV", le32(h + 4), h[2], 0, 0 };
            if ((kind != 1 && kind != 0xFFFE) || bits != 16) return false;
            if (inf.channels < 1 || inf.channels > 2 || inf.rate < 8000 || inf.rate > 48000) return false;
            fmt = true;
        } else if (!memcmp(h, "data", 4)) {
            if (!fmt) return false;
            data_start = pos + 8;
            data_end = n > size - data_start ? size : data_start + n;
            uint32_t bps = inf.rate * inf.channels * 2;
            inf.kbps = bps * 8 / 1000;
            inf.length_ms = (uint64_t)(data_end - data_start) * 1000 / bps;
            go_to(data_start);
            return true;
        }
        if (n > size - pos - 8) return false;
        pos += 8 + n + (n & 1);
    }
    return false;
}

bool dec_open(const char *path, DecInfo *info)
{
    dec_close();
    fd = open(path, O_RDONLY);
    if (fd < 0) return false;
    long size = lseek(fd, 0, SEEK_END);
    uint8_t h[12] = { 0 };
    lseek(fd, 0, SEEK_SET);
    if (size < 44 || read(fd, h, 12) != 12) { dec_close(); return false; }
    is_wav = !memcmp(h, "RIFF", 4) && !memcmp(h + 8, "WAVE", 4);
    if (!(is_wav ? open_wav(size) : open_mp3(size))) { dec_close(); return false; }
    *info = inf;
    return true;
}

void dec_close(void)
{
    if (fd >= 0) close(fd);
    if (mp3) MP3FreeDecoder(mp3);
    fd = -1;
    mp3 = NULL;
    left = 0;
}

static void widen(int16_t *out, int n)   // mono to stereo, in place
{
    for (int i = n - 1; i >= 0; i--) out[i * 2] = out[i * 2 + 1] = out[i];
}

int dec_read(int16_t *out)
{
    if (fd < 0) return -1;
    if (left < LOW) refill();
    if (is_wav) {
        int size = inf.channels * 2, n = left / size;
        if (!n) return -1;
        if (n > DEC_MAX) n = DEC_MAX;
        memcpy(out, ptr, n * size);
        ptr += n * size; left -= n * size;
        if (inf.channels == 1) widen(out, n);
        return n;
    }
    // Resume at the next real frame, stepping over damage
    Frame h;
    int skipped = 0;
    while (left >= 4 && !(parse_frame(ptr, &h) && h.rate == inf.rate)) {
        ptr++; left--;
        if (++skipped == BUF / 2) return 0;
    }
    if (left < 4) return file_pos < data_end ? 0 : -1;
    if (left < h.bytes) {
        if (file_pos >= data_end) return -1;
        refill();
        if (left < h.bytes) return -1;
    }
    uint8_t *p = ptr;
    int n = left;
    int err = MP3Decode(mp3, &p, &n, out, 0);
    if (err == ERR_MP3_NONE) {
        MP3FrameInfo m;
        MP3GetLastFrameInfo(mp3, &m);
        ptr = p; left = n;
        int count = m.outputSamps / (m.nChans ? m.nChans : 1);
        if (m.nChans == 1) widen(out, count);
        return count;
    }
    if (err == ERR_MP3_MAINDATA_UNDERFLOW) {   // normal just after a seek
        ptr += h.bytes; left -= h.bytes;
        memset(out, 0, h.samples * 4);
        return h.samples;
    }
    ptr++; left--;
    return 0;
}

uint32_t dec_seek(uint32_t ms)
{
    if (fd < 0) return 0;
    if (ms > inf.length_ms) ms = inf.length_ms;
    uint32_t bytes = data_end - data_start;
    if (is_wav) {
        uint32_t frame = mul_div(ms, inf.rate, 1000);
        uint32_t off = frame * inf.channels * 2;
        go_to(data_start + (off < bytes ? off : bytes));
        return ms;
    }
    uint32_t off;
    if (have_toc && ms < inf.length_ms) {
        // toc[i] is how far into the file, out of 256, i% of the time is
        uint32_t t = mul_div(ms, 100 * 256, inf.length_ms);
        int i = t >> 8;
        int a = toc[i], b = i < 99 ? toc[i + 1] : 256;
        off = mul_div(a * 256 + (b - a) * (int)(t & 255), bytes, 65536);
    } else {
        off = mul_div(ms, bytes, inf.length_ms);
    }
    go_to(data_start + (off < bytes ? off : bytes));
    MP3FreeDecoder(mp3);
    mp3 = MP3InitDecoder();
    if (!mp3) dec_close();
    return ms;
}
