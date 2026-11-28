// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Parrot Cart contributors
//
// arcscreen.h -- an arcade picture on the console as a Graphics II bitmap,
// and the frame lists that send it. Part of lib/arcade (README.md there).
//
// The console's screen is a bitmap: each third's name table holds names
// 0-255 in order, so every 8x1 run of pixels has a pattern byte and a
// colour byte of its own (two TMS9918 colours). arc_screen_t keeps two
// copies: the picture wanted, and the console's video RAM as the lists so
// far leave it. A list sends what differs, a run at a time, from where the
// last list stopped, and when nothing differs it sends what's there again
// (the time has to be filled either way, and a byte the console misread
// is then put right).
//
// Draw a picture by 8-pixel runs (arc_screen_span), or as a whole 256x192
// canvas (arc_screen_canvas). A run keeps the console's colour byte where
// the new pixels allow it, so a still picture costs nothing to send.
//
// Two kinds of list:
//   arc_screen_plain_list  the console waits for the vertical blank: the
//                          sound bytes (tones, or silence) and the changes
//   arc_screen_pcm_list    back to back, with ARC_PCM_N samples (arcdac.h)
//                          evenly spaced and the changes between them
// Going from samples to plain lists takes two short lists (the first one
// doesn't start in the blank); the lists handle that themselves.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "arclist.h"

#define ARC_W       256
#define ARC_H       192
#define ARC_BYTES   6144                // pattern bytes, and as many colour bytes
#define ARC_PATTERNS 0x0000             // the console's tables (cvframes' Graphics II)
#define ARC_COLOURS  0x2000
#define ARC_NAMES    0x1800
#define ARC_BLACK   1

typedef struct {
    uint32_t pictures;                  // arc_screen_canvas calls, and arc_screen_done
    uint32_t pat_bytes, col_bytes;      // changes sent
    uint32_t refreshed;                 // bytes sent again
    uint32_t runs;
    uint32_t settled;                   // lists that ended with nothing left to send
    uint32_t pcm_lists, plain_lists;
    uint32_t t_max;                     // the longest plain list, in cycles from the NMI
} arc_screen_stats_t;

typedef struct {
    // the console's video RAM as the lists so far leave it, and the picture wanted
    uint8_t vram_pat[ARC_BYTES], vram_col[ARC_BYTES];
    uint8_t want_pat[ARC_BYTES], want_col[ARC_BYTES];
    bool names_done;                    // the name tables are sent (once)
    uint16_t names_at;
    uint16_t cursor;                    // where the next list looks for changes
    uint16_t refresh_at;                // where sending the same again got to
    bool dirty;                         // want_* may differ from vram_* somewhere
    uint32_t bands;                     // the same, a bit for each band of 8 lines (256 bytes)
    uint8_t resync;                     // plain lists to go before the blank part is safe again
    arc_screen_stats_t stats;
} arc_screen_t;

void arc_screen_init(arc_screen_t *s);

// 8 pixels, TMS9918 colours 1-15, at byte a of the tables ((y / 8) * 256 +
// (x / 8) * 8 + y % 8): the two colours the console shows for them, keeping
// its colour byte where the pixels allow it. Then arc_screen_band(s, a / 256)
// once a band is done (or arc_screen_done once the picture is).
void arc_screen_span(arc_screen_t *s, unsigned a, const uint8_t c[8]);
static inline void arc_screen_band(arc_screen_t *s, unsigned band) {
    s->bands |= 1u << band;
    s->dirty = true;
}
// the picture is done: count it (the lists send it either way)
static inline void arc_screen_done(arc_screen_t *s) { s->stats.pictures++; }
// a whole picture: 256 x 192 pixels, TMS9918 colours (0 is black)
void arc_screen_canvas(arc_screen_t *s, const uint8_t *px);
// the changes not sent yet, in bytes (a picture the lists can't keep up with)
uint32_t arc_screen_backlog(const arc_screen_t *s);
// the console's screen as the lists leave it, or the picture wanted: 256 x 192 TMS9918 colours
void arc_screen_shown(const arc_screen_t *s, uint8_t *px);
void arc_screen_wanted(const arc_screen_t *s, uint8_t *px);

// A plain list into out (CVF_LIST_MAX of room): psg's n bytes (0: none;
// the whole chip's, every list, so a misread byte lasts a list at most),
// then the changes. Returns its length.
size_t arc_screen_plain_list(arc_screen_t *s, uint8_t *out, const uint8_t *psg, int n);
// A back-to-back list into out: p's samples (arc_dac_samples) and the
// changes between them. Returns its length.
size_t arc_screen_pcm_list(arc_screen_t *s, uint8_t *out, const arc_pcm_t *p);

// ---- colours -------------------------------------------------------------------------
// the TMS9918's colours as 0xRRGGBB (lib/tms9918_rgb.h's)
extern const uint32_t arc_tms_rgb[16];
// the nearest TMS9918 colour (1-15) to rgb in OKLab, but `avoid` (0: none);
// a grey (little colour in it) only to black, grey or white. Check the
// result by eye: the nearest can be the wrong hue (porting.md, "The arcade
// picture"), and a plugin keeps a short list of its own picks.
uint8_t arc_nearest(uint32_t rgb, int avoid);
// true if TMS9918 colour c is at least as near a as b (in OKLab)
bool arc_nearer(int c, int a, int b);
