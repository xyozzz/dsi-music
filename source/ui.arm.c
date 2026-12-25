#include <stdio.h>
#include <string.h>
#include "assets.h"
#include "ui.h"

#define FIVE(v) ((((v) & 255) * 31 + 127) / 255)   // the screens have 5 bits per colour
#define RGB(hex) (uint16_t)(0x8000 | FIVE((hex) >> 16) | FIVE((hex) >> 8) << 5 | FIVE(hex) << 10)
// Colours from the concept
#define GREY RGB(0x737373)
#define PALE RGB(0xC8CFD9)
#define WHITE RGB(0xFFFFFF)
#define BLACK RGB(0x000000)
// And a few to go with them
#define DARK RGB(0x20242C)
#define MUTED RGB(0x59616E)
#define DIM RGB(0xA4A8B0)
#define CARD RGB(0xDDE2EA)
#define PRESS RGB(0x585858)

Screen ui_top, ui_bottom;
uint16_t ui_art[ART_SIZE * ART_SIZE];
bool ui_have_art;
uint16_t ui_background[SCR_W * SCR_H];
bool ui_have_background;

static Screen *scr;
static int cx0, cy0, cx1, cy1;   // drawing stays inside this box

static void clip(Screen *s, int x0, int y0, int x1, int y1)
{
    scr = s; cx0 = x0; cy0 = y0; cx1 = x1; cy1 = y1;
}

static void touch_rows(int y0, int y1)
{
    if (scr->dirty0 >= scr->dirty1) { scr->dirty0 = y0; scr->dirty1 = y1; return; }
    if (y0 < scr->dirty0) scr->dirty0 = y0;
    if (y1 > scr->dirty1) scr->dirty1 = y1;
}

static inline uint16_t mix(uint16_t under, uint16_t over, int a)   // a: 0-32
{
    uint32_t u = (under | under << 16) & 0x03E07C1F, o = (over | over << 16) & 0x03E07C1F;
    uint32_t r = ((u * (32 - a) + o * a) >> 5) & 0x03E07C1F;
    return 0x8000 | r | r >> 16;
}

static void rect(int x0, int y0, int x1, int y1, uint16_t c, int a)
{
    if (x0 < cx0) x0 = cx0;
    if (y0 < cy0) y0 = cy0;
    if (x1 > cx1) x1 = cx1;
    if (y1 > cy1) y1 = cy1;
    if (x0 >= x1 || y0 >= y1) return;
    touch_rows(y0, y1);
    for (int y = y0; y < y1; y++) {
        uint16_t *p = scr->px + y * SCR_W;
        if (a == 32) for (int x = x0; x < x1; x++) p[x] = c;
        else for (int x = x0; x < x1; x++) p[x] = mix(p[x], c, a);
    }
}

static void round_rect(int x0, int y0, int x1, int y1, uint16_t c, int a)
{
    rect(x0 + 3, y0, x1 - 3, y0 + 1, c, a);
    rect(x0 + 1, y0 + 1, x1 - 1, y0 + 3, c, a);
    rect(x0, y0 + 3, x1, y1 - 3, c, a);
    rect(x0 + 1, y1 - 3, x1 - 1, y1 - 1, c, a);
    rect(x0 + 3, y1 - 1, x1 - 3, y1, c, a);
}

static void glyph(const Font *f, const Glyph *g, int x, int y, uint16_t c)
{
    x += g->x; y += g->y;
    if (x >= cx1 || x + g->w <= cx0 || y >= cy1 || y + g->h <= cy0) return;
    touch_rows(y < cy0 ? cy0 : y, y + g->h > cy1 ? cy1 : y + g->h);
    const uint8_t *bits = f->bits + g->off;
    for (int v = 0; v < g->h; v++) {
        if (y + v < cy0 || y + v >= cy1) continue;
        uint16_t *p = scr->px + (y + v) * SCR_W + x;
        for (int u = 0, i = v * g->w; u < g->w; u++, i++) {
            int a = i & 1 ? bits[i >> 1] >> 4 : bits[i >> 1] & 15;
            if (!a || x + u < cx0 || x + u >= cx1) continue;
            p[u] = a == 15 ? c : mix(p[u], c, a * 2 + 1);
        }
    }
}

static const Glyph *find(const Font *f, uint32_t cp)
{
    int lo = 0, hi = f->count - 1;
    while (lo <= hi) {
        int m = (lo + hi) / 2;
        if (f->glyphs[m].cp == cp) return &f->glyphs[m];
        if (f->glyphs[m].cp < cp) lo = m + 1; else hi = m - 1;
    }
    return &f->glyphs[f->count - 1];   // the "unknown" sign
}

static uint32_t next_char(const char **s)
{
    const uint8_t *p = (const uint8_t *)*s;
    uint32_t c = *p++;
    if (c >= 0xC0) {
        int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
        c &= 0x3F >> more;
        while (more-- && *p >> 6 == 2) c = c << 6 | (*p++ & 63);
    }
    *s = (const char *)p;
    return c;
}

static bool combining(uint32_t c) { return c >= 0x300 && c < 0x370; }

static int text_width(const Font *f, const char *s)
{
    int w = 0;
    while (*s) {
        uint32_t c = next_char(&s);
        if (!combining(c)) w += find(f, c)->adv;
    }
    return w;
}

static void text(const Font *f, int x, int y, const char *s, uint16_t c)
{
    while (*s && x < cx1) {
        uint32_t ch = next_char(&s);
        if (combining(ch)) continue;
        const Glyph *g = find(f, ch);
        glyph(f, g, x, y, c);
        x += g->adv;
    }
}

// Cuts long text with "..."
static void text_fit(const Font *f, int x, int y, int width, const char *s, uint16_t c)
{
    if (text_width(f, s) <= width) { text(f, x, y, s, c); return; }
    const Glyph *dots = find(f, 0x2026);
    int end = x + width - dots->adv;
    while (*s) {
        uint32_t ch = next_char(&s);
        if (combining(ch)) continue;
        const Glyph *g = find(f, ch);
        if (x + g->adv > end) break;
        glyph(f, g, x, y, c);
        x += g->adv;
    }
    glyph(f, dots, x, y, c);
}

static void draw_icon(int i, int x, int y, uint16_t c) { glyph(&icons, &icons.glyphs[i], x, y, c); }

// ---- Top screen ----

#define ART_X 16
#define ART_Y 55
#define TEXT_X 102
#define TEXT_R 246
#define TITLE_Y 52
#define BAR_X0 108
#define BAR_X1 236
#define BAR_Y 106

static int title_w, title_wait, title_at, last_x = -1, last_sec = -1, last_total = -1;
static bool last_playing;

void ui_new_title(void)
{
    title_wait = 120;
    title_at = 0;
}

static void draw_title(const UiState *s)
{
    clip(&ui_top, TEXT_X, TITLE_Y, TEXT_R, TITLE_Y + 23);
    rect(cx0, cy0, cx1, cy1, GREY, 32);
    text(&font_big, TEXT_X - title_at, TITLE_Y, s->tags.title, WHITE);
    if (title_at) text(&font_big, TEXT_X - title_at + title_w + 40, TITLE_Y, s->tags.title, WHITE);
}

static void draw_progress(const UiState *s)
{
    char t[16];
    uint32_t len = s->info.length_ms, pos = s->pos_ms;
    clip(&ui_top, TEXT_X, BAR_Y - 8, SCR_W, BAR_Y + 28);
    rect(cx0, cy0, cx1, cy1, GREY, 32);
    rect(BAR_X0 + 3, BAR_Y - 1, BAR_X1 - 3, BAR_Y + 1, BLACK, 32);
    draw_icon(ICON_RING, BAR_X0 - 4, BAR_Y - 4, BLACK);
    draw_icon(ICON_RING, BAR_X1 - 4, BAR_Y - 4, BLACK);
    if (s->playing) draw_icon(ICON_HEAD, last_x - 5, BAR_Y - 7, PALE);
    else {
        rect(last_x - 5, BAR_Y - 6, last_x - 1, BAR_Y + 6, PALE, 32);
        rect(last_x + 1, BAR_Y - 6, last_x + 5, BAR_Y + 6, PALE, 32);
    }
    snprintf(t, sizeof t, "%u:%02u", (unsigned)(pos / 60000), (unsigned)(pos / 1000 % 60));
    text(&font_small, BAR_X0 - 4, BAR_Y + 9, t, WHITE);
    snprintf(t, sizeof t, "%u:%02u", (unsigned)(len / 60000), (unsigned)(len / 1000 % 60));
    text(&font_small, BAR_X1 + 4 - text_width(&font_small, t), BAR_Y + 9, t, WHITE);
}

void ui_draw_top(const UiState *s)
{
    clip(&ui_top, 0, 0, SCR_W, SCR_H);
    rect(0, 0, SCR_W, SCR_H, GREY, 32);
    if (ui_have_art) {
        for (int y = 0; y < ART_SIZE; y++)
            memcpy(ui_top.px + (ART_Y + y) * SCR_W + ART_X, ui_art + y * ART_SIZE, ART_SIZE * 2);
    } else {
        rect(ART_X, ART_Y, ART_X + ART_SIZE, ART_Y + ART_SIZE, PALE, 32);
        draw_icon(ICON_NOTE, ART_X + 20, ART_Y + 19, GREY);
    }
    title_w = text_width(&font_big, s->tags.title);
    draw_title(s);
    clip(&ui_top, TEXT_X, TITLE_Y + 23, TEXT_R, TITLE_Y + 42);
    text_fit(&font_small, TEXT_X, TITLE_Y + 23, TEXT_R - TEXT_X,
             s->error ? s->error : s->tags.artist[0] ? s->tags.artist : "Unknown artist", s->error ? WHITE : PALE);
    last_x = -1;
    ui_tick_top(s);
}

void ui_tick_top(const UiState *s)
{
    uint32_t len = s->info.length_ms;
    int x = BAR_X0 + 9 + (len ? (uint64_t)s->pos_ms * (BAR_X1 - BAR_X0 - 18) / len : 0);
    int sec = s->pos_ms / 1000;
    if (x != last_x || sec != last_sec || s->playing != last_playing || (int)len != last_total) {
        last_x = x; last_sec = sec; last_playing = s->playing; last_total = len;
        draw_progress(s);
    }
    if (title_w > TEXT_R - TEXT_X) {
        if (title_wait) { title_wait--; return; }
        static int slow;
        if (slow ^= 1) return;
        if (++title_at >= title_w + 40) ui_new_title();
        draw_title(s);
    }
}

// ---- Bottom screen ----

static void draw_background(void)
{
    if (ui_have_background) {
        memcpy(ui_bottom.px, ui_background, sizeof ui_background);
        touch_rows(0, SCR_H);
    } else rect(0, 0, SCR_W, SCR_H, PALE, 32);
}

static void draw_details(const UiState *s)
{
    char quality[48], place[32];
    snprintf(quality, sizeof quality, "%s, %d kbps, %d.%d kHz", s->info.format ? s->info.format : "?",
             s->info.kbps, s->info.rate / 1000, s->info.rate % 1000 / 100);
    snprintf(place, sizeof place, "%d of %d", s->song + 1, s->count);
    const char *rows[][2] = {
        { "Album", s->tags.album }, { "Year", s->tags.year }, { "Genre", s->tags.genre },
        { "Track", s->tags.track }, { "Audio", s->info.rate ? quality : "" }, { "Song", place },
    };
    int n = 0;
    for (int i = 0; i < 6; i++) n += rows[i][1][0] != 0;
    int h = n * 20 + 12, y = (LIST_H - h) / 2;
    round_rect(12, y, 244, y + h, CARD, ui_have_background ? 25 : 32);
    y += 7;
    for (int i = 0; i < 6; i++) {
        if (!rows[i][1][0]) continue;
        text(&font_small, 24, y, rows[i][0], MUTED);
        text_fit(&font_small, 74, y, 160, rows[i][1], DARK);
        y += 20;
    }
}

int ui_max_scroll(int count)
{
    int m = count * ROW_H - LIST_H;
    return m > 0 ? m : 0;
}

static void draw_list(const UiState *s)
{
    if (ui_have_background) rect(0, 0, SCR_W, LIST_H, CARD, 23);
    for (int i = s->scroll / ROW_H; i < s->count; i++) {
        int y = i * ROW_H - s->scroll;
        if (y >= LIST_H) break;
        bool now = i == s->song;
        if (i == s->sel) round_rect(4, y + 1, 246, y + ROW_H - 1, GREY, 32);
        uint16_t c = i == s->sel ? WHITE : DARK;
        if (now) draw_icon(ICON_HEAD, 11, y + 9, i == s->sel ? PALE : GREY);
        text_fit(&font_small, 28, y + 7, 212, s->names[i], c);
    }
    int max = ui_max_scroll(s->count);
    if (max) {
        int bar = LIST_H * LIST_H / (s->count * ROW_H);
        if (bar < 12) bar = 12;
        int y = s->scroll * (LIST_H - bar) / max;
        rect(250, y, 253, y + bar, GREY, 32);
    }
}

Button ui_button_at(int x, int y)
{
    if (y < LIST_H) return BTN_NONE;
    int b = x * BTN_COUNT / SCR_W;
    return b < 0 || b >= BTN_COUNT ? BTN_NONE : (Button)b;
}

void ui_draw_bottom(const UiState *s, Button pressed)
{
    clip(&ui_bottom, 0, 0, SCR_W, SCR_H);
    draw_background();
    clip(&ui_bottom, 0, 0, SCR_W, LIST_H);
    if (s->show_list) draw_list(s); else draw_details(s);

    clip(&ui_bottom, 0, LIST_H, SCR_W, SCR_H);
    rect(0, LIST_H, SCR_W, SCR_H, GREY, 32);
    for (int b = 0; b < BTN_COUNT; b++) {
        int x0 = b * SCR_W / BTN_COUNT, x1 = (b + 1) * SCR_W / BTN_COUNT;
        int icon = b == BTN_LIST ? ICON_SONGS : b == BTN_SHUFFLE ? ICON_SHUFFLE : b == BTN_PREV ? ICON_PREV
                 : b == BTN_PLAY ? (s->playing ? ICON_PAUSE : ICON_PLAY) : b == BTN_NEXT ? ICON_NEXT
                 : s->repeat == REPEAT_ONE ? ICON_REPEAT_ONE : ICON_REPEAT;
        bool toggle = b == BTN_LIST || b == BTN_SHUFFLE || b == BTN_REPEAT;
        bool on = b == BTN_LIST ? s->show_list : b == BTN_SHUFFLE ? s->shuffle : s->repeat != REPEAT_OFF;
        if (b == (int)pressed) round_rect(x0 + 2, LIST_H + 4, x1 - 2, SCR_H - 4, PRESS, 32);
        draw_icon(icon, (x0 + x1) / 2 - 10, LIST_H + 14, toggle && !on ? DIM : WHITE);
        if (toggle && on) rect((x0 + x1) / 2 - 8, SCR_H - 10, (x0 + x1) / 2 + 8, SCR_H - 8, PALE, 32);
    }
}

void ui_message(const char *const *lines)
{
    clip(&ui_bottom, 0, 0, SCR_W, SCR_H);
    rect(0, 0, SCR_W, SCR_H, PALE, 32);
    for (int y = 24; *lines; lines++, y += 20) text(&font_small, 16, y, *lines, DARK);
}
