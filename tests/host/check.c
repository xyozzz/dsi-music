// Runs the player's portable parts on a PC. See tests/run.sh.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../source/decoder.h"
#include "../../source/image.h"
#include "../../source/queue.h"
#include "../../source/tags.h"
#include "../../source/ui.h"

static int16_t pcm[DEC_MAX * 2];

static void ppm(const char *path)
{
    FILE *f = fopen(path, "wb");
    fprintf(f, "P6 %d %d 255\n", SCR_W, SCR_H * 2);
    for (int i = 0; i < SCR_W * SCR_H * 2; i++) {
        uint16_t c = i < SCR_W * SCR_H ? ui_top.px[i] : ui_bottom.px[i - SCR_W * SCR_H];
        for (int k = 0; k < 3; k++) fputc((c >> k * 5 & 31) * 255 / 31, f);
    }
    fclose(f);
}

static void art(const Tags *t, const char *path)
{
    ui_have_art = t->art_len && image_load(path, t->art_pos, t->art_len, t->art_unsync,
                                           ui_art, ART_SIZE, ART_SIZE, NULL) == IMG_OK;
}

static int tests_queue(void)
{
    for (int n = 1; n < 40; n++) {
        queue_init(n, n * 77);
        for (int i = 1; i < n; i++) if (queue_next(false) != i) return 1;
        if (queue_next(false) != -1 || queue_next(true) != 0) return 2;
        queue_pick(n / 2);
        queue_shuffle(true);
        for (int round = 0; round < 5; round++) {
            char seen[40] = { 0 };
            seen[queue_current()] = 1;
            for (int i = 1; i < n; i++) {
                int s = queue_next(false);
                if (s < 0 || seen[s]++) return 3;
            }
            int last = queue_current(), s = queue_next(true);
            if (n > 1 && s == last) return 4;
            queue_pick(s);
            if (queue_current() != s) return 5;
        }
        int s = queue_current();
        queue_shuffle(false);
        if (queue_current() != s || (s + 1 < n && queue_next(false) != s + 1)) return 6;
    }
    return 0;
}

int main(int argc, char **argv)
{
    if (!strcmp(argv[1], "queue")) return tests_queue();
    DecInfo in = { 0 };
    Tags t;
    tags_read(argv[2], &t);
    bool ok = dec_open(argv[2], &in);
    if (!strcmp(argv[1], "info")) {
        art(&t, argv[2]);
        printf("%d|%s|%d|%d|%d|%u|%s|%s|%s|%s|%s|%s|%d\n", ok, in.format ? in.format : "", in.rate, in.channels,
               in.kbps, (unsigned)in.length_ms, t.title, t.artist, t.album, t.year, t.genre, t.track, ui_have_art);
    } else if (!strcmp(argv[1], "pcm")) {   // pcm FILE OUT [seek ms]
        if (argc > 4) dec_seek(atoi(argv[4]));
        FILE *f = fopen(argv[3], "wb");
        for (int n; (n = dec_read(pcm)) >= 0;) fwrite(pcm, 4, n, f);
        fclose(f);
    } else if (!strcmp(argv[1], "fuzz")) {  // must not crash or hang, whatever is in the file
        art(&t, argv[2]);
        for (int i = 0; ok && i < 4; i++) {
            dec_seek(in.length_ms / 4 * i);
            for (int k = 0; k < 400 && dec_read(pcm) >= 0; k++) {}
        }
    } else if (!strcmp(argv[1], "ui")) {    // ui FILE OUT list|details [background]
        static char *names[] = { "01 First Light", "02 Long VBR", "03 Кириллица", "04 No Tags 320", "05 Mono 22k",
                                 "06 A file name that is much too long to fit on the row", "07 Seven", "08 Eight" };
        UiState s = { .tags = t, .info = in, .pos_ms = in.length_ms / 3, .playing = true, .shuffle = true,
                      .repeat = REPEAT_ALL, .count = 8, .names = names, .song = 1, .sel = 5, .scroll = 64 };
        s.show_list = !strcmp(argv[4], "list");
        art(&t, argv[2]);
        if (argc > 5) ui_have_background = image_load(argv[5], 0, 0, false, ui_background, SCR_W, SCR_H, NULL) == IMG_OK;
        ui_new_title();
        ui_draw_top(&s);
        ui_draw_bottom(&s, BTN_NONE);
        ppm(argv[3]);
    }
    dec_close();
    return 0;
}
