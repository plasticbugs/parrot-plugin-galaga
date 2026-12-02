// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart contributors
//
// Galaga: Namco's Galaga (1981) on the ColecoVision, from the user's own
// MAME set (galaga.zip: NEEDS /ARCADE/galaga.zip, wherever the menu found
// it, or under an older menu /ARCADE, then /GALAGA).
//
// The board (src/gg.c: three Z80s, the 06XX, the 51XX and 54XX as MB88
// MCUs, the WSG and the 54XX's noise through MAME's discrete circuit)
// follows MAME 0.288's galaga.cpp exactly; src/play.c runs it a list at a
// time and makes the picture and the sound. This file starts the console,
// reads the ROMs from the card, takes the controls and sends the lists.
//
// Keypad 3 (or a USB pad's Home) opens the settings page: the board's DIP
// switches by MAME's names (lib/dips, src/galaga_dips.h), kept in
// galaga.dip next to the set. The game stops while it's up. Galaga reads
// its switches when it starts, so a change starts the board again.
//
// The note on the menu after RESET (32 characters at most):
//   "GALAGA 30/s 0L 11.2ms p0 s0 h0"   pictures a second (30 at most), lists
//                                the console ran again since the start (L,
//                                late), and the average time a list took,
//                                the last second; then the cart's bus loop's
//                                counts since the start (cvf_bus_counts): p,
//                                addresses that looked like a select for two
//                                samples and weren't; s, selects taken as
//                                their read ended; h, addresses that looked
//                                like the header ($8000) and weren't
//   "GALAGA: 2 missing, 51xx.bin"   the card's set lacks 2 files, the first
//                                   of them 51xx.bin
#include <stdio.h>
#include <string.h>

#include "pico/stdlib.h"

#include "arcade/arcdac.h"
#include "arcade/arcroms.h"
#include "cvdiag.h"
#include "cvframes.h"
#include "cvinput.h"
#include "cvsd.h"
#include "cvusb.h"
#include "dips/dipsarc.h"
#include "dips/dipscard.h"
#include "font8.h"
#include "galaga_dips.h"
#include "gbkernel.h"
#include "gg.h"
#include "ggroms.h"
#include "handoff.h"
#include "play.h"

static uint8_t list[CVF_LIST_MAX];
static fs_t fs;
static dips_t dips;                     // the settings page, and the board's switches
static char dips_dir[FS_LNAME];
static const char *dips_where;          // the set's folder: galaga.dip goes there
static uint8_t sector[512];
static arc_late_t late;
static bool page_closed;                // the note's counts start again

static void tick(void) { cvf_task(time_us_32()); }

static void send(size_t n) {
    while (!cvf_publish(list, n)) {
        cvf_task(time_us_32());
        cvusb_task();
    }
}

// ---- a message, when the game can't start -------------------------------------------------
static void text(int col, int row, const char *s, uint8_t colour) {
    for (; *s; s++, col++) {
        const int c = *s >= 32 && *s < 96 ? *s : '?';
        play_glyph(col, row, font8[c - 32], colour);
    }
}
// the plugin's icon (src/icon.txt), 4 pixels to a dot: 4 x 4 characters
// from character col, row, white with a light red tail
static void rocket(int col, int row) {
    static const char *const icon[8] = {"...#....", "...#....", "..###...", ".#.#.#..",
                                        "##.#.##.", "#..#..#.", "...#....", "........"};
    for (int cy = 0; cy < 4; cy++)
        for (int cx = 0; cx < 4; cx++) {
            uint8_t lines[8];
            for (int l = 0; l < 8; l++) {
                const char *r = icon[(cy * 8 + l) / 4];
                lines[l] = 0;
                for (int i = 0; i < 8; i++) lines[l] |= (uint8_t)((r[(cx * 8 + i) / 4] == '#') << (7 - i));
            }
            play_glyph(col + cx, row + cy, lines, cy >= 2 ? 9 : 15);
        }
}
static void __attribute__((noreturn)) stop(const char *l1, const char *l2, const char *l3, const char *note) {
    play_black();
    rocket(14, 2);
    text(2, 7, "GALAGA", 11);
    text(2, 10, l1, 15);
    text(2, 12, l2, 14);
    text(2, 13, l3, 14);
    text(2, 21, "RESET: BACK TO THE MENU", 14);
    cvf_note(note);
    static arc_dac_t quiet;
    arc_dac_init(&quiet);
    uint8_t psg[10];
    const int np = arc_dac_silence(&quiet, psg);
    for (;;) send(arc_screen_plain_list(&play_screen, list, psg, np));
}

// ---- the controls ------------------------------------------------------------------------
// porting.md's arcade keys: the stick or the d-pad; either fire button or
// any face button; keypad * or # (a pad's minus) for a coin; keypad 1 (a
// pad's plus) for one player, keypad 2 for two; and the settings page's
// keys (dips_keys: keypad 3 or a pad's Home opens it)
static unsigned controls(play_in_t *in) {
    uint8_t joy, fire, lines;
    cvf_input(&joy, &fire, &lines);
    const int key = cvin_decode_key(lines);
    uint32_t dirs = 0, buttons = 0;
    gamepad_t p;
    if (cvusb_pad(0, &p)) {
        dirs = cvusb_pad_dirs(&p);
        buttons = p.buttons;
    }
    in->left = !(joy & 8) || (dirs & GP_LEFT);
    in->right = !(joy & 2) || (dirs & GP_RIGHT);
    in->fire = (fire & 3) != 3 || (buttons & (GP_SOUTH | GP_EAST | GP_WEST | GP_NORTH));
    in->coin = key == CVIN_STAR || key == CVIN_HASH || (buttons & GP_MINUS);
    in->start1 = key == 1 || (buttons & GP_PLUS);
    in->start2 = key == 2;
    return dips_keys(!(joy & 1) || (dirs & GP_UP), !(joy & 4) || (dirs & GP_DOWN), in->left, in->right, in->fire, key, -1,
                     buttons & GP_HOME);
}

// ---- the settings page (lib/dips) ------------------------------------------------------------
// While it's up the board waits where it is, and the lists are plain ones:
// the page and silence.
static void page_open(void *ctx) {
    (void)ctx;
    dips_arc_open(&play_screen);
}
static void page_list(void *ctx) {
    (void)ctx;
    uint8_t psg[10];
    send(dips_arc_list(&dips, &play_screen, list, psg, play_silence(psg)));
}
// the page closed: a change is kept (dips_frame saved it) and the board
// starts again; nothing changed, and the game's picture comes back
static void page_back(void *ctx, bool changed) {
    (void)ctx;
    if (changed) {
        if (!dips.saved) cvf_note("GALAGA: settings not saved");
        gg_dswa = dips_port(&dips, 0, gg_dswa);
        gg_dswb = dips_port(&dips, 1, gg_dswb);
        play_restart();
    } else {
        play_redraw();
    }
    arc_late_start(&late, cvf_frames(), cvf_waiting());
    page_closed = true;
}
static const dips_calls_t page = {page_open, page_list, page_back};

uint32_t play_us(void) { return time_us_32(); }

int main(void) {
    static const cvf_config_t cfg = {gbkernel_bin, GBKERNEL_BIN_LEN, handoff_bin, HANDOFF_BIN_LEN};
    cvf_start(&cfg);
    cvd_start();
    cvusb_start();
    cvf_note("GALAGA");
    arc_screen_init(&play_screen);

    if (!cvsd_card_in() || !cvsd_init() || fs_mount(&fs, cvsd_read) != FS_OK)
        stop("NO CARD", "", "", "GALAGA: no card");
    // a zip's directory and one packed ROM with the ROM after it, in the
    // picture's scratch (the biggest ROM is 4 KB)
    bool menu;
    const uint32_t found = arc_roms_need(&fs, 0, CVPLUGIN_NEED0, "/GALAGA", "/GALAGA.ZIP", gg_roms, GG_NROMS,
                                         play_scratch, sizeof play_scratch, tick, &menu);
    if (found != ARC_ROMS_ALL(GG_NROMS)) {
        const char *first;
        const int missing = arc_roms_missing(gg_roms, GG_NROMS, found, &first);
        static char line[40], note[48];
        snprintf(line, sizeof line, "%d OF %d MISSING: %s", missing, GG_NROMS, first);
        for (char *c = line; *c; c++)
            if (*c >= 'a' && *c <= 'z') *c = (char)(*c - 32);
        snprintf(note, sizeof note, "GALAGA: %d missing, %s", missing, first);   // (32 characters at most)
        if (menu) {                     // the set the menu gave: it asks for another next time
            cvsd_need_bad(0);
            stop("THAT ISN'T GALAGA'S SET", "PICK IT AGAIN NEXT TIME", line, note);
        }
        stop("PUT MAME'S GALAGA.ZIP", "IN /ARCADE ON THE CARD", line, note);
    }

    // the settings: galaga.dip next to the set, if it's there
    fs_set_writer(&fs, cvsd_write);
    dips_init(&dips, &galaga_dips);
    dips_where = dips_folder(&fs, "/GALAGA", dips_dir);
    if (dips_load(&dips, &fs, dips_where, sector)) {
        gg_dswa = dips_port(&dips, 0, gg_dswa);
        gg_dswb = dips_port(&dips, 1, gg_dswb);
    }

    play_start();
    arc_late_start(&late, cvf_frames(), cvf_waiting());
    uint32_t t_note = time_us_32(), pics = 0, work_us = 0, lists = 0;
    for (;;) {
        play_in_t in;
        const unsigned keys = controls(&in);
        if (!dips_frame(&dips, keys, &fs, dips_where, sector, &page, NULL)) {
            cvusb_task();
            if (page_closed) {
                page_closed = false;
                t_note = time_us_32();
                pics = play_run.pictures;
                work_us = lists = 0;
            }
            continue;
        }
        const uint32_t t0 = time_us_32();
        const size_t n = play_list(list, &in);
        work_us += time_us_32() - t0;
        lists++;
        send(n);
        arc_late_published(&late);
        cvf_task(time_us_32());
        cvusb_task();
        if (time_us_32() - t_note >= 1000000) {
            static char note[80];
            const uint32_t tenths = lists ? (work_us + lists * 50) / (lists * 100) : 0;
            uint32_t p, sel, h;
            cvf_bus_counts(&p, &sel, &h);
            const unsigned long pics_s = (unsigned long)(play_run.pictures - pics),
                                late_n = (unsigned long)arc_late(&late, cvf_frames(), cvf_waiting());
            int len = snprintf(note, sizeof note, "GALAGA %lu/s %luL %lu.%lums p%lu s%lu h%lu", pics_s, late_n,
                               (unsigned long)(tenths / 10), (unsigned long)(tenths % 10), (unsigned long)p,
                               (unsigned long)sel, (unsigned long)h);
            if (len > 32)                   // (big counts: whole milliseconds, so the bus counts fit)
                snprintf(note, sizeof note, "GALAGA %lu/s %luL %lums p%lu s%lu h%lu", pics_s, late_n,
                         (unsigned long)((tenths + 5) / 10), (unsigned long)p, (unsigned long)sel, (unsigned long)h);
            cvf_note(note);
            pics = play_run.pictures;
            work_us = 0;
            lists = 0;
            t_note += 1000000;
        }
    }
}
