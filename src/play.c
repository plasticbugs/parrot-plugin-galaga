// SPDX-License-Identifier: BSD-3-Clause
// play.c -- the game a list at a time (play.h).
#include "play.h"

#include <string.h>

#include "arcade/arcdac.h"
#include "cvscale.h"
#include "gg.h"
#include "ggsnd.h"
#include "ggvid.h"

// the samples' gain: DAC levels for MAME's full scale, times 64 (ggsnd.h)
#ifndef PLAY_GAIN
#define PLAY_GAIN 120000.0f            // tools/loudness.sh: about -22 dBFS, an ordinary cartridge's level
#endif
#ifndef PLAY_HOT
#if defined(__arm__)
#define PLAY_HOT __attribute__((section(".time_critical.play")))   // (in RAM either way: porting.md)
#else
#define PLAY_HOT
#endif
#endif

arc_screen_t play_screen;
arc_run_t play_run;
uint32_t play_coins;
static arc_dac_t dac;
static arc_coin_t coin;
static gg_pic_t keep[2];                // the picture's state at a VBLANK, for the list it falls in

// ---- the colours -------------------------------------------------------------------------
// each pen's TMS9918 colour: the nearest (arc_nearest), but the game's
// white, which is a little blue (dedeff), is white, not grey
static uint8_t tms[GGVID_PENS];
static void colours_init(void) {
    for (int i = 0; i < GGVID_PENS; i++) tms[i] = i ? arc_nearest(ggvid_rgb[i], 0) : ARC_BLACK;
    for (int i = 1; i < GGVID_PENS; i++)
        if (ggvid_rgb[i] == 0xdedeff) tms[i] = 15;
}

// ---- the play area -----------------------------------------------------------------------
#define PLAY_RUN0 6                     // its first 8-pixel column (x 48)
// 32 lines of the game's, then 24 of the screen's; before the game, the
// ROMs' scratch (play.h)
uint8_t play_scratch[PLAY_SCRATCH];
static uint8_t *const chunk = play_scratch;
static uint8_t *const scaled = play_scratch + GGVID_CHUNK * GGVID_PLAY_W;
_Static_assert(PLAY_SCRATCH >= GGVID_CHUNK * GGVID_PLAY_W + GGVID_CHUNK * 3 / 4 * GGVID_PLAY_W * 3 / 4, "play_scratch");

// A bit for each 8-pixel run of the screen (a byte of the tables) last
// drawn all black: most of the play area is black from one picture to the
// next, and a black run that was black is left as it is (its colour and
// pattern bytes wanted are what drawing it again would give).
static uint32_t black_was[ARC_BYTES / 32];
static const uint8_t black8[8] = {ARC_BLACK, ARC_BLACK, ARC_BLACK, ARC_BLACK, ARC_BLACK, ARC_BLACK, ARC_BLACK, ARC_BLACK};

static PLAY_HOT void draw_play(const gg_pic_t *p) {
    enum { W = GGVID_PLAY_W * 3 / 4, LINES = GGVID_CHUNK * 3 / 4 };
    bool band_drawn = false;
    for (int c = 0; c < GGVID_PLAY_H / GGVID_CHUNK; c++) {
        ggvid_chunk(p, c, chunk);
        cvscale34(chunk, GGVID_PLAY_W, GGVID_PLAY_W, GGVID_CHUNK, 0, GGVID_PLAY_W, scaled, W);
        for (int l = 0; l < LINES; l++) {
            const unsigned y = (unsigned)(c * LINES + l);
            const uint8_t *src = scaled + l * W;
            const unsigned a0 = (y >> 3) * 256 + PLAY_RUN0 * 8 + (y & 7);
            for (int r = 0; r < W / 8; r++, src += 8) {
                const unsigned a = a0 + (unsigned)r * 8;
                uint32_t *const bw = &black_was[a >> 5];
                const uint32_t bit = 1u << (a & 31);
                uint32_t w0, w1;
                memcpy(&w0, src, 4);
                memcpy(&w1, src + 4, 4);
                if ((w0 | w1) == 0) {           // pen 0: black
#ifndef PLAY_NO_SKIP
                    if (*bw & bit) continue;
#endif
                    *bw |= bit;
                    arc_screen_span(&play_screen, a, black8);
                } else {
                    *bw &= ~bit;
                    uint8_t px[8];
                    for (int i = 0; i < 8; i++) px[i] = tms[src[i]];
                    arc_screen_span(&play_screen, a, px);
                }
                band_drawn = true;
            }
            if ((y & 7) == 7) {
#ifdef PLAY_NO_SKIP
                band_drawn = true;
#endif
                if (band_drawn) arc_screen_band(&play_screen, y >> 3);
                band_drawn = false;
            }
        }
    }
}

// ---- the status rows, in the margins ----------------------------------------------------
// The game's status rows are the turned screen's rows 0 and 1 (1UP, HIGH
// SCORE, 2UP and the scores) and 34 and 35 (the ships in reserve or
// CREDIT, and the stage badges), 28 characters each. Each piece goes to a
// place in the margins at the arcade's size.
#define SPACE 0x24
#define HUD_W 32
#define HUD_H 24
static uint16_t hud_want[HUD_H][HUD_W], hud_drawn[HUD_H][HUD_W];   // code | colour << 8; 0xffff: not drawn

// cells col .. col + n - 1 of status row r to the margin's row y, from x
static inline void put(const gg_pic_t *p, int r, int col, int n, int y, int x) {
    for (int i = 0; i < n; i++) hud_want[y][x + i] = ggvid_hud_cell(p, r, col + i);
}

static bool is_credit(const gg_pic_t *p) {
    static const uint8_t word[6] = {0x0c, 0x1b, 0x0e, 0x0d, 0x12, 0x1d};   // C R E D I T in the game's characters
    for (int i = 0; i < 6; i++)
        if ((ggvid_hud_cell(p, 35, 1 + i) & 0x7f) != word[i]) return false;
    return true;
}

// a badge's top half that is the right half of one two wide (10, 20, 30 and 50)
static inline bool badge_right_half(int code) { return code == 0x3c || code == 0x40 || code == 0x44 || code == 0x48; }

static void hud_layout(const gg_pic_t *p) {
    for (int y = 0; y < HUD_H; y++)
        for (int x = 0; x < HUD_W; x++) hud_want[y][x] = SPACE;
    // the left margin, x 0-5
    put(p, 0, 0, 6, 0, 0);              // 1UP
    put(p, 1, 0, 6, 1, 0);              // its score (the ones in column 5)
    put(p, 0, 9, 4, 3, 1);              // HIGH
    put(p, 0, 14, 5, 4, 1);             // SCORE
    put(p, 1, 11, 6, 5, 0);             // the high score
    put(p, 0, 21, 6, 7, 0);             // 2UP
    put(p, 1, 21, 6, 8, 0);             // its score
    if (is_credit(p)) {
        put(p, 35, 1, 6, 22, 0);        // CREDIT
        put(p, 35, 7, 5, 23, 0);        // and how many
    } else {
        put(p, 34, 0, 6, 22, 0);        // the ships in reserve, three to a row, from the bottom
        put(p, 35, 0, 6, 23, 0);
        put(p, 34, 6, 6, 20, 0);
        put(p, 35, 6, 6, 21, 0);
    }
    // the right margin, x 27-31: the badges, from the status rows' right
    // end, right-aligned, five columns to a row from the bottom, a badge
    // never split
    int col = 27, pair = 0, x = 32;
    while (col >= 12 && pair < 4) {
        const int top = ggvid_hud_cell(p, 34, col) & 0x7f, bottom = ggvid_hud_cell(p, 35, col) & 0x7f;
        if (top == SPACE && bottom == SPACE) break;
        const int w = badge_right_half(top) && col > 12 ? 2 : 1;
        if (x - w < 27) {
            pair++;
            x = 32;
            if (pair >= 4) break;
        }
        x -= w;
        for (int i = 0; i < w; i++) {
            hud_want[22 - 2 * pair][x + i] = ggvid_hud_cell(p, 34, col - w + 1 + i);
            hud_want[23 - 2 * pair][x + i] = ggvid_hud_cell(p, 35, col - w + 1 + i);
        }
        col -= w;
    }
}

uint16_t play_hud_cell(int y, int x) { return hud_drawn[y][x]; }

static void draw_hud(const gg_pic_t *p) {
    hud_layout(p);
    for (int y = 0; y < HUD_H; y++) {
        bool any = false;
        for (int x = 0; x < HUD_W; x++) {
            const uint16_t v = hud_want[y][x];
            if (v == hud_drawn[y][x]) continue;
            hud_drawn[y][x] = v;
            uint8_t pens[64];
            ggvid_char(v & 0x7f, v >> 8, pens);
            for (int l = 0; l < 8; l++) {
                uint8_t px[8];
                for (int i = 0; i < 8; i++) px[i] = tms[pens[l * 8 + i]];
                arc_screen_span(&play_screen, (unsigned)(y * 256 + x * 8 + l), px);
            }
            any = true;
        }
        if (any) arc_screen_band(&play_screen, (unsigned)y);
    }
}

// ---- the whole screen black, and text on it ------------------------------------------------
void play_black(void) {
    for (unsigned a = 0; a < ARC_BYTES; a++) arc_screen_span(&play_screen, a, black8);
    for (unsigned b = 0; b < ARC_H / 8; b++) arc_screen_band(&play_screen, b);
    memset(black_was, 0xff, sizeof black_was);
}
void play_glyph(int col, int row, const uint8_t lines[8], uint8_t colour) {
    for (int l = 0; l < 8; l++) {
        uint8_t px[8];
        for (int i = 0; i < 8; i++) px[i] = (lines[l] >> (7 - i) & 1) ? colour : ARC_BLACK;
        const unsigned a = (unsigned)(row * 256 + col * 8 + l);
        arc_screen_span(&play_screen, a, px);
        black_was[a >> 5] &= ~(1u << (a & 31));
    }
    arc_screen_band(&play_screen, (unsigned)row);
}

// ---- the board ---------------------------------------------------------------------------
static void on_vblank(const gg_pic_t *p) { keep[arc_run_vblank(&play_run, gg_now())] = *p; }

void play_start(void) {
    gg_vblank_hook = on_vblank;
    gg_init();
    ggvid_init();
    colours_init();
    arc_screen_init(&play_screen);
    arc_dac_init(&dac);
    // the samples: a list's ARC_PCM_N in ARC_PCM_PERIOD_T of the console's
    // cycles; the gain puts the game at an ordinary cartridge's loudness
    // (tools/loudness.sh)
    ggsnd_pcm_init((uint64_t)ggsnd_wsg.rate * ARC_PCM_PERIOD_T, (uint64_t)ARC_PCM_N * ARC_CONSOLE_HZ,
                   (float)ARC_PCM_N * ARC_CONSOLE_HZ / ARC_PCM_PERIOD_T, PLAY_GAIN);
    memset(hud_drawn, 0xff, sizeof hud_drawn);
    play_black();
    arc_run_start(&play_run, gg_time(), ARC_CYCLES_Q16(GG_MAIN_HZ), 2600, 4);
}

// the stick: left and right, and with both held the one that came on last
static bool was_left, was_right, last_left;

size_t play_list(uint8_t *out, const play_in_t *in) {
    if (in->left && !was_left) last_left = true;
    if (in->right && !was_right) last_left = false;
    was_left = in->left;
    was_right = in->right;
    const bool left = in->left && (!in->right || last_left), right = in->right && (!in->left || !last_left);
    static bool coin_was;
    const bool coin_closed = arc_coin(&coin, in->coin);
    if (coin_closed && !coin_was) play_coins++;
    coin_was = coin_closed;
    // IN0 and IN1, low when pressed
    gg_in0 = (uint8_t)~((right ? 0x02 : 0) | (left ? 0x08 : 0));
    gg_in1 = (uint8_t)~((in->fire ? 0x01 : 0) | (in->start1 ? 0x04 : 0) | (in->start2 ? 0x08 : 0) | (coin_closed ? 0x10 : 0));

    gg_run_to(arc_run_next(&play_run));
    const int k = arc_run_picture(&play_run, play_screen.dirty);
    if (k >= 0) {
        draw_play(&keep[k]);
        draw_hud(&keep[k]);
        arc_screen_done(&play_screen);
    }
    static int16_t s[ARC_PCM_N];
    ggsnd_pcm(s, ARC_PCM_N);
    return arc_screen_pcm_list(&play_screen, out, arc_dac_samples(&dac, s, ARC_PCM_N));
}
