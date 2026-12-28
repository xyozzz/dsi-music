// DSi Music: plays the songs in the SD card's music folder
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <fat.h>
#include <filesystem.h>
#include <nds.h>
#include "audio.h"
#include "image.h"
#include "queue.h"
#include "quit.h"
#include "ui.h"

#ifndef MUSIC_DIR
#define MUSIC_DIR "sd:/music"
#endif

static UiState ui;
static char **files;              // file names; ui.names has them without the ending
static volatile uint32_t vblanks;
static uint32_t stashed_keys;     // pressed while a picture was loading
static bool art_wanted, lid_closed;
static Button pressed = BTN_NONE;

static void on_vblank(void) { vblanks++; }

// ---- Screens ----

static uint16_t *vram_top, *vram_bottom;

static void show(Screen *s, uint16_t *vram)
{
    if (s->dirty0 >= s->dirty1) return;
    int at = s->dirty0 * SCR_W, n = (s->dirty1 - s->dirty0) * SCR_W * 2;
    DC_FlushRange(s->px + at, n);
    dmaCopyWords(3, s->px + at, vram + at, n);
    s->dirty0 = s->dirty1 = 0;
}

static void show_both(void)
{
    show(&ui_top, vram_top);
    show(&ui_bottom, vram_bottom);
}

static void video_init(void)
{
    videoSetMode(MODE_5_2D);
    videoSetModeSub(MODE_5_2D);
    vramSetBankA(VRAM_A_MAIN_BG);
    vramSetBankC(VRAM_C_SUB_BG);
    vram_top = bgGetGfxPtr(bgInit(3, BgType_Bmp16, BgSize_B16_256x256, 0, 0));
    vram_bottom = bgGetGfxPtr(bgInitSub(3, BgType_Bmp16, BgSize_B16_256x256, 0, 0));
    lcdMainOnTop();
}

// Back to TWiLight Menu++
static void leave(void)
{
    audio_stop();
    powerOn(PM_BACKLIGHT_TOP | PM_BACKLIGHT_BOTTOM);
    swiWaitForVBlank();
    exit(0);
}

static void stop_with(const char *const *lines)
{
    ui_message(lines);
    show_both();
    do { swiWaitForVBlank(); scanKeys(); } while (!(keysDown() & KEY_START) && !quit_asked);
    leave();
}

// ---- Songs ----

static int by_name(const void *a, const void *b)
{
    return strcasecmp(*(char *const *)a, *(char *const *)b);
}

static bool is_song(const char *name)
{
    const char *dot = strrchr(name, '.');
    return name[0] != '.' && dot && (!strcasecmp(dot, ".mp3") || !strcasecmp(dot, ".wav"));
}

static int find_songs(void)
{
    DIR *d = opendir(MUSIC_DIR);
    if (!d) { mkdir(MUSIC_DIR, 0777); return 0; }
    int n = 0, room = 0;
    struct dirent *e;
    while ((e = readdir(d))) {
        if (e->d_type == DT_DIR || !is_song(e->d_name)) continue;
        if (n == room) {
            char **more = realloc(files, (room += 256) * sizeof *files);
            if (!more) break;
            files = more;
        }
        if (!(files[n] = strdup(e->d_name))) break;
        n++;
    }
    closedir(d);
    if (!n) return 0;
    qsort(files, n, sizeof *files, by_name);
    ui.names = malloc(n * sizeof *ui.names);
    for (int i = 0; ui.names && i < n; i++) {
        if (!(ui.names[i] = strdup(files[i]))) return 0;
        *strrchr(ui.names[i], '.') = 0;
    }
    return ui.names ? n : 0;
}

static const char *path_of(int song)
{
    static char path[800];
    snprintf(path, sizeof path, MUSIC_DIR "/%s", files[song]);
    return path;
}

// Runs over and over while a picture loads: keeps the sound and clock going,
// and gives up on the picture if a button is pressed
static bool while_loading(void)
{
    static uint32_t last;
    if (!audio_buffered()) audio_pump(1);
    if (vblanks == last) return false;
    last = vblanks;
    scanKeys();
    stashed_keys |= keysDown();
    ui.pos_ms = audio_pos_ms();
    if (!lid_closed) { ui_tick_top(&ui); show_both(); }
    return quit_asked || (stashed_keys & ~KEY_LID);
}

static bool quitting(void) { return quit_asked; }

static void load_background(void)
{
    static const char *const names[] = { "background.png", "background.jpg", "background.jpeg", "background.bmp" };
    char path[64];
    for (int i = 0; i < 4 && !ui_have_background; i++) {
        snprintf(path, sizeof path, MUSIC_DIR "/%s", names[i]);
        ui_have_background = image_load(path, 0, 0, false, ui_background, SCR_W, SCR_H, quitting) == IMG_OK;
    }
}

static void load_art(void)
{
    static uint16_t art[ART_SIZE * ART_SIZE];
    const Tags *t = &ui.tags;
    ImgResult r = image_load(path_of(ui.song), t->art_pos, t->art_len, t->art_unsync,
                             art, ART_SIZE, ART_SIZE, while_loading);
    if (r == IMG_STOPPED) return;   // tried again once things are quiet
    art_wanted = false;
    if (r == IMG_OK) {
        memcpy(ui_art, art, sizeof art);
        ui_have_art = true;
        ui_draw_top(&ui);
    }
}

static void scroll_to(int row)
{
    int y = row * ROW_H;
    if (y < ui.scroll) ui.scroll = y;
    if (y + ROW_H > ui.scroll + LIST_H) ui.scroll = y + ROW_H - LIST_H;
}

static bool open_song(int song, bool play)
{
    ui.song = song;
    ui.pos_ms = 0;
    memset(&ui.info, 0, sizeof ui.info);
    tags_read(path_of(song), &ui.tags);
    bool ok = audio_open(path_of(song), &ui.info);
    ui.error = ok ? NULL : "Can't play this file";
    if (ok && play) audio_play();
    ui.playing = audio_playing();
    ui_have_art = false;
    art_wanted = ui.tags.art_len > 0;
    ui_new_title();
    ui_draw_top(&ui);
    return ok;
}

static void next_song(bool automatic)
{
    bool play = ui.playing || automatic;
    // Step over files that can't be played, but don't go round forever
    for (int tries = 0; tries < ui.count; tries++) {
        int song = queue_next(!automatic || ui.repeat != REPEAT_OFF);
        if (song < 0) {   // the end of the list: stop at the start of the last song
            audio_pause();
            audio_seek(0);
            break;
        }
        if (open_song(song, play)) break;
    }
    ui.playing = audio_playing();
}

static void prev_song(void)
{
    if (audio_pos_ms() > 3000) { audio_seek(0); return; }
    bool play = ui.playing;
    for (int tries = 0; tries < ui.count; tries++)
        if (open_song(queue_prev(), play)) break;
}

static void pick_song(int song)
{
    ui.sel = song;
    queue_pick(song);
    open_song(song, true);
}

static void toggle_play(void)
{
    if (audio_playing()) audio_pause(); else audio_play();
    ui.playing = audio_playing();
}

static void seek_by(int ms)
{
    int to = (int)audio_pos_ms() + ms;
    audio_seek(to < 0 ? 0 : to);
}

// ---- Buttons and touch ----

static void press(Button b)
{
    switch (b) {
    case BTN_LIST:
        ui.show_list ^= 1;
        if (ui.show_list) { ui.sel = ui.song; scroll_to(ui.sel); }
        break;
    case BTN_SHUFFLE: ui.shuffle ^= 1; queue_shuffle(ui.shuffle); break;
    case BTN_PREV: prev_song(); break;
    case BTN_PLAY: toggle_play(); break;
    case BTN_NEXT: next_song(false); break;
    case BTN_REPEAT: ui.repeat = (ui.repeat + 1) % 3; break;
    default: break;
    }
}

// Returns true if the bottom screen needs redrawing
static bool handle_touch(uint32_t down, uint32_t held)
{
    static bool active, moved;
    static int start_y, start_scroll, last_y;
    touchPosition t;
    if (held & KEY_TOUCH) {
        touchRead(&t);
        if (!t.rawx || !t.rawy) return false;
        if (!active) {
            active = true;
            moved = false;
            start_y = last_y = t.py;
            start_scroll = ui.scroll;
            pressed = ui_button_at(t.px, t.py);
            return pressed != BTN_NONE;
        }
        last_y = t.py;
        if (pressed != BTN_NONE || start_y >= LIST_H || !ui.show_list) return false;
        if (abs(last_y - start_y) > 6) moved = true;
        if (!moved) return false;
        int to = start_scroll + start_y - last_y, max = ui_max_scroll(ui.count);
        to = to < 0 ? 0 : to > max ? max : to;
        if (to == ui.scroll) return false;
        ui.scroll = to;
        return true;
    }
    if (!active) return false;
    active = false;
    if (pressed != BTN_NONE) {
        Button b = pressed;
        pressed = BTN_NONE;
        press(b);
    } else if (ui.show_list && !moved && start_y < LIST_H) {
        int row = (ui.scroll + start_y) / ROW_H;
        if (row < ui.count) pick_song(row);
    }
    return true;
}

static bool handle_keys(uint32_t down, uint32_t repeat)
{
    if (lid_closed) down &= KEY_L | KEY_R;   // these can still be reached
    if (down & KEY_L) prev_song();
    if (down & KEY_R) next_song(false);
    if (lid_closed) return down;
    if (down & KEY_X) press(BTN_LIST);
    if (down & KEY_Y) press(BTN_SHUFFLE);
    if (down & KEY_SELECT) press(BTN_REPEAT);
    if (ui.show_list) {
        int move = !!(repeat & KEY_DOWN) - !!(repeat & KEY_UP)
                 + (!!(repeat & KEY_RIGHT) - !!(repeat & KEY_LEFT)) * (LIST_H / ROW_H);
        if (move) {
            ui.sel += move;
            if (ui.sel < 0) ui.sel = 0;
            if (ui.sel >= ui.count) ui.sel = ui.count - 1;
            scroll_to(ui.sel);
            return true;
        }
        if (down & KEY_A) { if (ui.sel == ui.song && !ui.error) toggle_play(); else pick_song(ui.sel); }
        if (down & KEY_B) ui.show_list = false;
    } else {
        if (down & KEY_A) toggle_play();
        if (repeat & KEY_RIGHT) seek_by(5000);
        if (repeat & KEY_LEFT) seek_by(-5000);
    }
    return down & (KEY_L | KEY_R | KEY_X | KEY_Y | KEY_SELECT | KEY_A | KEY_B);
}

static void handle_lid(bool closed)
{
    if (closed == lid_closed) return;
    lid_closed = closed;
    if (closed) powerOff(PM_BACKLIGHT_TOP | PM_BACKLIGHT_BOTTOM);
    else powerOn(PM_BACKLIGHT_TOP | PM_BACKLIGHT_BOTTOM);
}

int main(int argc, char **argv)
{
    defaultExceptionHandler();
    video_init();
    irqSet(IRQ_VBLANK, on_vblank);
    irqEnable(IRQ_VBLANK);
    quit_init();
#ifdef TEST_BUILD
    if (!nitroFSInit(NULL)) stop_with((const char *const[]) { "No songs in the test build.", NULL });
#else
    if (!isDSiMode()) stop_with((const char *const[]) {
        "This needs a DSi running in DSi mode.", "", "In TWiLight Menu++, press Y on this app",
        "and set Run in to DSi mode.", "", "START: exit", NULL });
    setCpuClock(true);
    if (!fatInitDefault()) stop_with((const char *const[]) {
        "Can't read the SD card.", "", "START: exit", NULL });
#endif
    disableSleep();   // music goes on with the lid closed
    keysSetRepeat(24, 6);

    ui_message((const char *const[]) { "Loading...", NULL });
    show_both();
    load_background();
    ui.count = find_songs();
    if (!ui.count) stop_with((const char *const[]) {
        "No songs yet.", "", "Put MP3 or WAV files in the folder", "called music on your SD card, then",
        "start this again.", "", "START: exit", NULL });
    audio_init();
    if (!queue_init(ui.count, time(NULL) ^ TIMER0_DATA << 16)) stop_with((const char *const[]) {
        "Not enough memory.", "", "START: exit", NULL });

    ui.show_list = true;
    open_song(0, false);
    ui_draw_bottom(&ui, pressed);

    int start_held = 0;
    for (;;) {
        if (quit_asked) leave();
        // Decode a little each frame: 3 is about five times what playing needs
        uint32_t frame = vblanks;
        for (int i = 0; i < 3 && vblanks == frame; i++) audio_pump(1);
        if (audio_finished()) {
            if (ui.repeat == REPEAT_ONE) audio_seek(0);
            else next_song(true);
            ui_draw_bottom(&ui, pressed);
        }
        if (art_wanted && !lid_closed && !stashed_keys && !(keysHeld() & ~KEY_LID) && audio_buffered()) load_art();

        if (!lid_closed) { ui.pos_ms = audio_pos_ms(); ui_tick_top(&ui); }
        if (vblanks == frame) swiWaitForVBlank();
        if (!lid_closed) show_both();

        scanKeys();
        uint32_t down = keysDown() | stashed_keys, held = keysHeld();
        stashed_keys = 0;
        handle_lid(held & KEY_LID);
        // Paused with the lid closed: sleep properly, to save the battery
        if (lid_closed && !audio_playing()) { systemSleep(); continue; }

        bool redraw = handle_keys(down, keysDownRepeat() | (down & ~keysDown()));
        if (!lid_closed) redraw |= handle_touch(down, held);
        if (redraw) ui_draw_bottom(&ui, pressed);

        start_held = held & KEY_START ? start_held + 1 : 0;
        if (start_held > 45) leave();
    }
}
