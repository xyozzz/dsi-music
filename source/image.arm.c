#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "image.h"

// stb_image can't be stopped halfway, so give up by jumping out of it.
// Its memory is tracked here to be freed afterwards.
static void *held[32];

static void *img_realloc(void *p, size_t n)
{
    for (int i = 0; i < 32; i++) {
        if (held[i] != p) continue;
        void *q = realloc(p, n);
        if (q) held[i] = q;
        return q;
    }
    return NULL;
}
static void *img_malloc(size_t n) { return img_realloc(NULL, n); }
static void img_free(void *p)
{
    if (!p) return;
    for (int i = 0; i < 32; i++) if (held[i] == p) held[i] = NULL;
    free(p);
}

#define STBI_MALLOC(n) img_malloc(n)
#define STBI_REALLOC(p, n) img_realloc(p, n)
#define STBI_FREE(p) img_free(p)
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#define STBI_NO_SIMD
#define STBI_NO_THREAD_LOCALS
#define STBI_NO_FAILURE_STRINGS
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_ONLY_BMP
#define STBI_MAX_DIMENSIONS 4096
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "stb/stb_image.h"
#pragma GCC diagnostic pop

static FILE *f;
static uint32_t remain;
static bool unsync, last_ff;
static bool (*on_tick)(void);
static jmp_buf stop;

static void tick(void)
{
    if (on_tick && on_tick()) longjmp(stop, 1);
}

static int rd(void *user, char *data, int size)
{
    tick();
    if ((uint32_t)size > remain) size = remain;
    int got = fread(data, 1, size, f);
    remain -= got;
    if (!unsync) return got;
    int o = 0;
    for (int i = 0; i < got; i++) {
        bool drop = last_ff && !data[i];
        last_ff = (uint8_t)data[i] == 0xFF;
        if (!drop) data[o++] = data[i];
    }
    return o ? o : got ? rd(user, data, size) : 0;
}
static void skp(void *user, int n)
{
    char tmp[128];
    while (n > 0) {
        int got = rd(user, tmp, n < 128 ? n : 128);
        if (got <= 0) return;
        n -= got;
    }
}
static int eof(void *user) { return !remain || feof(f); }

static void shrink(const uint8_t *src, int sw, int sh, uint16_t *out, int w, int h)
{
    static const uint8_t dither[4][4] = { {0, 4, 1, 5}, {6, 2, 7, 3}, {1, 5, 0, 4}, {7, 3, 6, 2} };
    // The largest middle part with the right shape
    int cw = sw, ch = sh;
    if ((int64_t)sw * h > (int64_t)sh * w) cw = sh * w / h; else ch = sw * h / w;
    if (cw < 1) cw = 1;
    if (ch < 1) ch = 1;
    int ox = (sw - cw) / 2, oy = (sh - ch) / 2;
    for (int y = 0; y < h; y++) {
        int y0 = oy + y * ch / h, y1 = oy + (y + 1) * ch / h;
        if (y1 <= y0) y1 = y0 + 1;
        for (int x = 0; x < w; x++) {
            int x0 = ox + x * cw / w, x1 = ox + (x + 1) * cw / w;
            if (x1 <= x0) x1 = x0 + 1;
            uint32_t c[3] = { 0, 0, 0 }, n = (x1 - x0) * (y1 - y0);
            for (int v = y0; v < y1; v++) {
                const uint8_t *p = src + (v * sw + x0) * 3;
                for (int u = x0; u < x1; u++, p += 3) { c[0] += p[0]; c[1] += p[1]; c[2] += p[2]; }
            }
            uint16_t px = 0x8000;
            for (int i = 0; i < 3; i++) {
                int v = c[i] / n + dither[y & 3][x & 3];
                px |= (v > 255 ? 31 : v >> 3) << i * 5;
            }
            out[y * w + x] = px;
        }
        if (!(y & 3)) tick();
    }
}

ImgResult image_load(const char *path, uint32_t pos, uint32_t len, bool uns,
                     uint16_t *out, int w, int h, bool (*t)(void))
{
    static const stbi_io_callbacks io = { rd, skp, eof };
    volatile ImgResult result = IMG_BAD;
    f = fopen(path, "rb");
    if (!f) return IMG_BAD;
    setvbuf(f, NULL, _IOFBF, 16384);
    on_tick = t;
    unsync = uns;
    if (setjmp(stop)) result = IMG_STOPPED;
    else {
        int sw, sh, n;
        for (int pass = 0; pass < 2; pass++) {
            fseek(f, pos, SEEK_SET);
            remain = len ? len : 0xFFFFFFFF;
            last_ff = false;
            if (!pass) {
                if (!stbi_info_from_callbacks(&io, NULL, &sw, &sh, &n)) break;
                if ((int64_t)sw * sh > IMAGE_MAX_PIXELS) break;
                continue;
            }
            uint8_t *px = stbi_load_from_callbacks(&io, NULL, &sw, &sh, &n, 3);
            if (!px) break;
            shrink(px, sw, sh, out, w, h);
            result = IMG_OK;
        }
    }
    fclose(f);
    for (int i = 0; i < 32; i++) { free(held[i]); held[i] = NULL; }
    return result;
}
