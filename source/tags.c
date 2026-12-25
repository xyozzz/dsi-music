#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tags.h"

static const char *const genres[] = {
    "Blues", "Classic Rock", "Country", "Dance", "Disco", "Funk", "Grunge", "Hip-Hop", "Jazz", "Metal",
    "New Age", "Oldies", "Other", "Pop", "R&B", "Rap", "Reggae", "Rock", "Techno", "Industrial",
    "Alternative", "Ska", "Death Metal", "Pranks", "Soundtrack", "Euro-Techno", "Ambient", "Trip-Hop",
    "Vocal", "Jazz+Funk", "Fusion", "Trance", "Classical", "Instrumental", "Acid", "House", "Game",
    "Sound Clip", "Gospel", "Noise", "Alternative Rock", "Bass", "Soul", "Punk", "Space", "Meditative",
    "Instrumental Pop", "Instrumental Rock", "Ethnic", "Gothic", "Darkwave", "Techno-Industrial",
    "Electronic", "Pop-Folk", "Eurodance", "Dream", "Southern Rock", "Comedy", "Cult", "Gangsta",
    "Top 40", "Christian Rap", "Pop/Funk", "Jungle", "Native American", "Cabaret", "New Wave",
    "Psychedelic", "Rave", "Showtunes", "Trailer", "Lo-Fi", "Tribal", "Acid Punk", "Acid Jazz",
    "Polka", "Retro", "Musical", "Rock & Roll", "Hard Rock",
};
#define GENRES (int)(sizeof genres / sizeof *genres)

// Reads the tag, undoing "unsynchronisation" when the whole tag has it
static FILE *f;
static bool unsync, last_ff;
static uint32_t remain;    // file bytes left in the tag

static int get(void)
{
    if (!remain) return -1;
    int c = fgetc(f);
    remain--;
    if (unsync && last_ff && c == 0) {
        last_ff = false;
        return get();
    }
    last_ff = c == 0xFF;
    return c;
}

static bool get_bytes(uint8_t *p, uint32_t n)
{
    while (n--) {
        int c = get();
        if (c < 0) return false;
        *p++ = c;
    }
    return true;
}

static void skip(uint32_t n)
{
    if (unsync) { while (n-- && get() >= 0) {} return; }
    if (n > remain) n = remain;
    fseek(f, n, SEEK_CUR);
    remain -= n;
}

static int put_utf8(char *out, int at, int size, uint32_t c)
{
    int n = c < 0x80 ? 1 : c < 0x800 ? 2 : c < 0x10000 ? 3 : 4;
    if (at + n >= size) return -1;
    if (n == 1) out[at] = c;
    else {
        for (int i = n - 1; i > 0; i--) { out[at + i] = 0x80 | (c & 63); c >>= 6; }
        out[at] = (0xF00 >> n) | c;
    }
    return at + n;
}

// enc: 0 Latin-1, 1 UTF-16 with a byte order mark, 2 UTF-16BE, 3 UTF-8
static void to_utf8(char *out, int size, const uint8_t *p, int n, int enc)
{
    int at = 0;
    bool big = enc == 2;
    if (enc == 1 && n >= 2) {
        big = p[0] == 0xFE;
        if ((p[0] ^ p[1]) == 1) { p += 2; n -= 2; }
    }
    while (n > 0) {
        uint32_t c = *p;
        int used = 1;
        if (enc == 1 || enc == 2) {
            if (n < 2) break;
            c = big ? p[0] << 8 | p[1] : p[1] << 8 | p[0];
            used = 2;
            if (c >> 10 == 0x36 && n >= 4) {
                uint32_t d = big ? p[2] << 8 | p[3] : p[3] << 8 | p[2];
                c = 0x10000 + ((c & 0x3FF) << 10) + (d & 0x3FF);
                used = 4;
            }
        } else if (enc == 3 && c >= 0xC0) {
            int len = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : 2;
            if (len > n) break;
            c &= 0x7F >> len;
            for (int i = 1; i < len; i++) c = c << 6 | (p[i] & 63);
            used = len;
        }
        if (!c) break;
        p += used; n -= used;
        if (c == 0xFEFF) continue;
        int next = put_utf8(out, at, size, c < 32 ? ' ' : c);
        if (next < 0) break;
        at = next;
    }
    while (at && out[at - 1] == ' ') at--;
    out[at] = 0;
}

static void fix_genre(char *g, int size)
{
    // "17", "(17)" and "(17)Rock" are all in use
    const char *p = g + (*g == '(');
    char *end;
    long n = strtol(p, &end, 10);
    if (end == p) return;
    if (*g == '(') {
        if (*end != ')') return;
        if (end[1]) { memmove(g, end + 1, strlen(end + 1) + 1); return; }
    } else if (*end) return;
    if (n >= 0 && n < GENRES) snprintf(g, size, "%s", genres[n]);
    else *g = 0;
}

static uint32_t syncsafe(const uint8_t *p)
{
    return (p[0] & 127) << 21 | (p[1] & 127) << 14 | (p[2] & 127) << 7 | (p[3] & 127);
}

static int undo_unsync(uint8_t *p, int n)
{
    int o = 0;
    for (int i = 0; i < n; i++) {
        p[o++] = p[i];
        if (p[i] == 0xFF && i + 1 < n && !p[i + 1]) i++;
    }
    return o;
}

static bool id3v2(Tags *t)
{
    static const struct { char v2[4], v3[5]; uint16_t at, size; } want[] = {
#define FIELD(a, b, m) { a, b, offsetof(Tags, m), sizeof ((Tags *)0)->m }
        FIELD("TT2", "TIT2", title), FIELD("TP1", "TPE1", artist), FIELD("TAL", "TALB", album),
        FIELD("TCO", "TCON", genre), FIELD("TYE", "TYER", year), FIELD("TYE", "TDRC", year),
        FIELD("TRK", "TRCK", track),
    };
    uint8_t h[10];
    if (fread(h, 1, 10, f) != 10 || memcmp(h, "ID3", 3)) return false;
    int ver = h[3];
    if (ver < 2 || ver > 4) return false;
    remain = syncsafe(h + 6);
    unsync = (h[5] & 0x80) && ver < 4;
    last_ff = false;
    if ((h[5] & 0x40) && ver > 2) {   // extended header
        if (!get_bytes(h, 4)) return false;
        uint32_t n = ver == 4 ? syncsafe(h) - 4 : (uint32_t)h[0] << 24 | h[1] << 16 | h[2] << 8 | h[3];
        skip(n);
    }
    bool cover = false;
    int idl = ver == 2 ? 3 : 4;
    while (remain > 10) {
        uint32_t n;
        int flags = 0;
        if (!get_bytes(h, ver == 2 ? 6 : 10) || !h[0]) break;
        if (ver == 2) n = h[3] << 16 | h[4] << 8 | h[5];
        else {
            n = ver == 4 ? syncsafe(h + 4) : (uint32_t)h[4] << 24 | h[5] << 16 | h[6] << 8 | h[7];
            flags = h[9];
        }
        if (n > remain) break;
        bool frame_unsync = ver == 4 && (flags & 2);
        bool packed = ver == 4 ? flags & 0x0C : ver == 3 && (flags & 0xC0);   // compressed or encrypted
        if (ver == 4 && (flags & 1) && n >= 4) { skip(4); n -= 4; }
        if (packed || !n) { skip(n); continue; }

        if (h[0] == 'T') {
            for (unsigned i = 0; i < sizeof want / sizeof *want; i++) {
                if (memcmp(h, ver == 2 ? want[i].v2 : want[i].v3, idl)) continue;
                static uint8_t text[520];
                uint32_t take = n < sizeof text ? n : sizeof text;
                if (!get_bytes(text, take)) return true;
                n -= take;
                if (frame_unsync) take = undo_unsync(text, take);
                to_utf8((char *)t + want[i].at, want[i].size, text + 1, take - 1, text[0]);
                break;
            }
        } else if (!memcmp(h, ver == 2 ? "PIC" : "APIC", idl)) {
            // Encoding, type of file, kind of picture, description, then the picture
            int enc = get(), c;
            n--;
            if (ver == 2) { for (int i = 0; i < 3 && n; i++, n--) get(); }
            else while (n && (n--, c = get()) > 0) {}
            int kind = n ? (n--, get()) : 0;
            if (enc == 1 || enc == 2) {
                while (n >= 2) { int a = get(), b = get(); n -= 2; if (a <= 0 && b <= 0) break; }
            } else while (n && (n--, c = get()) > 0) {}
            if (n && (!t->art_len || (kind == 3 && !cover))) {   // 3 = front cover
                t->art_pos = ftell(f);
                t->art_len = n;
                t->art_unsync = unsync || frame_unsync;
                cover = kind == 3;
            }
        }
        skip(n);
    }
    return true;
}

static void id3v1(Tags *t)
{
    uint8_t b[128];
    if (fseek(f, -128, SEEK_END) || fread(b, 1, 128, f) != 128 || memcmp(b, "TAG", 3)) return;
    if (!t->title[0]) to_utf8(t->title, sizeof t->title, b + 3, 30, 0);
    if (!t->artist[0]) to_utf8(t->artist, sizeof t->artist, b + 33, 30, 0);
    if (!t->album[0]) to_utf8(t->album, sizeof t->album, b + 63, 30, 0);
    if (!t->year[0]) to_utf8(t->year, sizeof t->year, b + 93, 4, 0);
    if (!t->track[0] && !b[125] && b[126]) snprintf(t->track, sizeof t->track, "%d", b[126]);
    if (!t->genre[0] && b[127] < GENRES) snprintf(t->genre, sizeof t->genre, "%s", genres[b[127]]);
}

static bool looks_utf8(const uint8_t *p, int n)
{
    for (int i = 0; i < n && p[i]; i++) {
        if (p[i] < 0x80) continue;
        int more = p[i] >= 0xF0 ? 3 : p[i] >= 0xE0 ? 2 : p[i] >= 0xC2 ? 1 : 0;
        if (!more) return false;
        while (more--) if (++i >= n || p[i] >> 6 != 2) return false;
    }
    return true;
}

static void riff(Tags *t)
{
    uint8_t h[12];
    uint32_t pos = 12;
    for (int i = 0; i < 64; i++) {
        if (fseek(f, pos, SEEK_SET) || fread(h, 1, 8, f) != 8) return;
        uint32_t n = h[4] | h[5] << 8 | h[6] << 16 | (uint32_t)h[7] << 24;
        if (n > 0x7FFFFFFF - pos - 9) return;
        if (!memcmp(h, "LIST", 4) && n >= 4 && fread(h, 1, 4, f) == 4 && !memcmp(h, "INFO", 4)) {
            for (uint32_t at = 4; at + 8 <= n;) {
                uint8_t text[256];
                fseek(f, pos + 8 + at, SEEK_SET);
                if (fread(h, 1, 8, f) != 8) return;
                uint32_t len = h[4] | h[5] << 8 | h[6] << 16 | (uint32_t)h[7] << 24;
                if (len > n - at - 8) return;
                int got = fread(text, 1, len < sizeof text ? len : sizeof text, f);
                int enc = looks_utf8(text, got) ? 3 : 0;
                if (!memcmp(h, "INAM", 4)) to_utf8(t->title, sizeof t->title, text, got, enc);
                else if (!memcmp(h, "IART", 4)) to_utf8(t->artist, sizeof t->artist, text, got, enc);
                else if (!memcmp(h, "IPRD", 4)) to_utf8(t->album, sizeof t->album, text, got, enc);
                else if (!memcmp(h, "IGNR", 4)) to_utf8(t->genre, sizeof t->genre, text, got, enc);
                else if (!memcmp(h, "ICRD", 4)) to_utf8(t->year, sizeof t->year, text, got, enc);
                at += 8 + len + (len & 1);
            }
            return;
        }
        pos += 8 + n + (n & 1);
    }
}

void tags_read(const char *path, Tags *t)
{
    memset(t, 0, sizeof *t);
    f = fopen(path, "rb");
    if (f) {
        char head[4] = { 0 };
        if (fread(head, 1, 4, f) == 4 && !memcmp(head, "RIFF", 4)) riff(t);
        else {
            fseek(f, 0, SEEK_SET);
            id3v2(t);
            id3v1(t);
        }
        fclose(f);
    }
    t->year[4] = 0;   // 2.4 tags may hold a full date
    fix_genre(t->genre, sizeof t->genre);
    if (!t->title[0]) {   // fall back to the file's name
        const char *name = strrchr(path, '/');
        name = name ? name + 1 : path;
        const char *dot = strrchr(name, '.');
        int n = dot && dot > name ? dot - name : (int)strlen(name);
        to_utf8(t->title, sizeof t->title, (const uint8_t *)name, n, 3);
    }
}
