// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Parrot Cart contributors
//
// arcscreen.c -- see arcscreen.h. From the cart's Time Pilot and Mappy
// plugins (tpcv.c, mpcv.c), which share it with Donkey Kong's and Q*bert's.
#include "arcscreen.h"

#include <math.h>
#include <string.h>

#if defined(PICO_ON_DEVICE) && PICO_ON_DEVICE
#define ARC_HOT __attribute__((section(".time_critical.arcscreen")))
#else
#define ARC_HOT
#endif

// ---- colours -------------------------------------------------------------------------
const uint32_t arc_tms_rgb[16] = {0x000000, 0x000000, 0x21C842, 0x5EDC78, 0x5455ED, 0x7D76FC, 0xD4524D, 0x42EBF5,
                                  0xFC5554, 0xFF7978, 0xD4C154, 0xE6CE80, 0x21B03B, 0xC95BBA, 0xCCCCCC, 0xFFFFFF};
static float tms_lab[16][3];
static uint16_t nearer[16][16];         // [c][a] bit b: c is at least as near a as b
static bool colours_ready;

static void oklab(uint32_t rgb, float *out) {
    float c[3];
    for (int i = 0; i < 3; i++) {
        const float v = (float)((rgb >> (16 - 8 * i)) & 255) / 255.0f;
        c[i] = v <= 0.04045f ? v / 12.92f : powf((v + 0.055f) / 1.055f, 2.4f);
    }
    const float l = cbrtf(0.4122214708f * c[0] + 0.5363325363f * c[1] + 0.0514459929f * c[2]);
    const float m = cbrtf(0.2119034982f * c[0] + 0.6806995451f * c[1] + 0.1073969566f * c[2]);
    const float s = cbrtf(0.0883024619f * c[0] + 0.2817188376f * c[1] + 0.6299787005f * c[2]);
    out[0] = 0.2104542553f * l + 0.7936177850f * m - 0.0040720468f * s;
    out[1] = 1.9779984951f * l - 2.4285922050f * m + 0.4505937099f * s;
    out[2] = 0.0259040371f * l + 0.7827717662f * m - 0.8086757660f * s;
}

static float d2(const float *a, const float *b) {
    const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
    return x * x + y * y + z * z;
}

static void colours_init(void) {
    for (int i = 1; i < 16; i++) oklab(arc_tms_rgb[i], tms_lab[i]);
    for (int c = 1; c < 16; c++)
        for (int a = 1; a < 16; a++)
            for (int b = 1; b < 16; b++)
                if (d2(tms_lab[c], tms_lab[a]) <= d2(tms_lab[c], tms_lab[b])) nearer[c][a] |= (uint16_t)(1u << b);
    colours_ready = true;
}

bool arc_nearer(int c, int a, int b) {
    if (!colours_ready) colours_init();
    return (nearer[c & 15][a & 15] >> (b & 15)) & 1;
}

uint8_t arc_nearest(uint32_t rgb, int avoid) {
    if (!colours_ready) colours_init();
    float lab[3];
    oklab(rgb, lab);
    const bool grey = lab[1] * lab[1] + lab[2] * lab[2] < 0.03f * 0.03f;
    uint8_t best = ARC_BLACK;
    float bd2 = 1e9f;
    for (int t = 1; t < 16; t++) {
        if (t == avoid || (grey && t != 1 && t != 14 && t != 15)) continue;
        const float d = d2(lab, tms_lab[t]);
        if (d < bd2) {
            bd2 = d;
            best = (uint8_t)t;
        }
    }
    return best;
}

// ---- the picture ---------------------------------------------------------------------
void arc_screen_init(arc_screen_t *s) {
    memset(s, 0, sizeof *s);
    if (!colours_ready) colours_init();
    s->dirty = true;
    s->bands = (1u << (ARC_BYTES / 256)) - 1;
}

// 8 pixels as a pattern byte and a colour byte, the colour byte kept as
// the console has it where it will do
ARC_HOT void arc_screen_span(arc_screen_t *s, unsigned a, const uint8_t c[8]) {
    const uint8_t vc = s->vram_col[a], vp = s->vram_pat[a];
    const uint8_t c0 = c[0];
    if (c[1] == c0 && c[2] == c0 && c[3] == c0 && c[4] == c0 && c[5] == c0 && c[6] == c0 && c[7] == c0) {
        const uint8_t vf = vc >> 4, vb = vc & 15;
        if (vf == c0 || vb == c0) {
            s->want_col[a] = vc;
            s->want_pat[a] = vf == vb ? vp : vf == c0 ? 0xFF : 0x00;
        } else {
            s->want_col[a] = (uint8_t)(c0 << 4 | c0);
            s->want_pat[a] = vp;
        }
        return;
    }
    {                                   // two colours
        uint8_t d = 0;
        unsigned m0 = 0;
        int i = 0;
        for (; i < 8; i++) {
            const uint8_t x = c[i];
            if (x == c0) m0 |= 0x80u >> i;
            else if (d && x != d) break;
            else d = x;
        }
        if (i == 8) {
            static const uint8_t pop4[16] = {0, 1, 1, 2, 1, 2, 2, 3, 1, 2, 2, 3, 2, 3, 3, 4};
            const int n0 = pop4[m0 & 15] + pop4[m0 >> 4];
            const uint8_t a1 = n0 > 4 ? c0 : n0 < 4 ? d : (c0 < d ? c0 : d), a2 = a1 == c0 ? d : c0;
            const uint8_t vf = vc >> 4, vb = vc & 15;
            uint8_t fg, bg;
            if (vf == a1 && vb == a2) { fg = a1; bg = a2; }
            else { fg = a2; bg = a1; }
            s->want_pat[a] = (uint8_t)(fg == c0 ? m0 : ~m0 & 0xFF);
            s->want_col[a] = (uint8_t)(fg << 4 | bg);
            return;
        }
    }
    uint8_t cnt[16] = {0};
    for (int i = 0; i < 8; i++) cnt[c[i] & 15]++;
    // the two most used (ties: the lower colour)
    uint8_t a1 = 0, a2 = 0;
    for (int k = 1; k < 16; k++)
        if (cnt[k] > cnt[a1] || (!a1 && cnt[k])) a1 = (uint8_t)k;
    for (int k = 1; k < 16; k++)
        if (k != a1 && cnt[k] && (!a2 || cnt[k] > cnt[a2])) a2 = (uint8_t)k;
    uint8_t fg, bg;
    const uint8_t vf = vc >> 4, vb = vc & 15;
    if (vf == a1 && vb == a2) { fg = a1; bg = a2; }
    else if (vf == a2 && vb == a1) { fg = a2; bg = a1; }
    else { fg = a2; bg = a1; }
    uint8_t pat = 0;
    for (int i = 0; i < 8; i++) {
        const uint8_t x = c[i];
        const bool on = x == fg || (x != bg && ((nearer[x & 15][fg] >> bg) & 1));
        pat = (uint8_t)(pat << 1 | on);
    }
    s->want_pat[a] = pat;
    s->want_col[a] = (uint8_t)(fg << 4 | bg);
}

void arc_screen_canvas(arc_screen_t *s, const uint8_t *px) {
    uint8_t c[8];
    for (int y = 0; y < ARC_H; y++)
        for (int cx = 0; cx < 32; cx++) {
            for (int i = 0; i < 8; i++) {
                const uint8_t v = px[y * ARC_W + cx * 8 + i] & 15;
                c[i] = v ? v : ARC_BLACK;
            }
            arc_screen_span(s, (unsigned)((y >> 3) * 256 + cx * 8 + (y & 7)), c);
        }
    s->bands = (1u << (ARC_BYTES / 256)) - 1;
    s->dirty = true;
    s->stats.pictures++;
}

static void screen_of(const uint8_t *pat, const uint8_t *col, uint8_t *px) {
    for (int y = 0; y < ARC_H; y++)
        for (int x = 0; x < ARC_W; x++) {
            const unsigned a = (unsigned)(((y >> 3) * 32 + (x >> 3)) * 8 + (y & 7));
            uint8_t c = col[a];
            c = (pat[a] & (0x80 >> (x & 7))) ? c >> 4 : c & 15;
            px[y * ARC_W + x] = c ? c : ARC_BLACK;
        }
}

void arc_screen_shown(const arc_screen_t *s, uint8_t *px) { screen_of(s->vram_pat, s->vram_col, px); }
void arc_screen_wanted(const arc_screen_t *s, uint8_t *px) { screen_of(s->want_pat, s->want_col, px); }

// ---- what the console needs ----------------------------------------------------------
static inline bool need_pat(const arc_screen_t *s, unsigned j) { return s->want_pat[j] != s->vram_pat[j]; }
static inline bool need_col(const arc_screen_t *s, unsigned j) { return s->want_col[j] != s->vram_col[j]; }

uint32_t arc_screen_backlog(const arc_screen_t *s) {
    uint32_t n = 0;
    for (unsigned j = 0; j < ARC_BYTES; j++) n += need_pat(s, j) + need_col(s, j);
    return n;
}

// The next bytes to send, from the cursor on: a run of colour bytes or of
// pattern bytes that differ, up to `most`, with gaps of up to 3 bytes that
// don't. Bands with no change are skipped whole.
ARC_HOT static bool next_run(arc_screen_t *s, bool *colour, unsigned *at, int *m, unsigned most) {
    if (!s->dirty) return false;
    unsigned i = s->cursor;
    int band = -1;
    for (unsigned k = 0; k < ARC_BYTES;) {
        if (!(i & 255)) {
            if (band >= 0) s->bands &= ~(1u << band);
            band = -1;
            if (k + 256 <= ARC_BYTES && !(s->bands >> (i >> 8) & 1)) {
                k += 256;
                i = i + 256 == ARC_BYTES ? 0 : i + 256;
                continue;
            }
            band = (int)(i >> 8);
        }
        if (!(i & 3) && k + 4 <= ARC_BYTES) {
            uint32_t w, v, wc, vc;
            memcpy(&w, s->want_pat + i, 4);
            memcpy(&v, s->vram_pat + i, 4);
            memcpy(&wc, s->want_col + i, 4);
            memcpy(&vc, s->vram_col + i, 4);
            if (w == v && wc == vc) {
                k += 4;
                i = i + 4 == ARC_BYTES ? 0 : i + 4;
                continue;
            }
        }
        const bool nc = need_col(s, i);
        if (!nc && !need_pat(s, i)) {
            k++;
            i = i + 1 == ARC_BYTES ? 0 : i + 1;
            continue;
        }
        s->cursor = (uint16_t)i;
        *colour = nc;
        *at = i;
        unsigned end = i + 1, gap = 0;
        for (unsigned j = i + 1; j < ARC_BYTES && j - i < most; j++) {
            if (nc ? need_col(s, j) : need_pat(s, j)) {
                end = j + 1;
                gap = 0;
            } else if (++gap > 3) {
                break;
            }
        }
        *m = (int)(end - i);
        return true;
    }
    s->dirty = false;
    return false;
}

static void put_run(arc_screen_t *s, arc_list_t *l, bool colour, unsigned at, int n) {
    uint8_t *d = arc_list_run(l, (uint16_t)((colour ? ARC_COLOURS : ARC_PATTERNS) + at), n);
    if (colour) {
        memcpy(d, s->want_col + at, (size_t)n);
        memcpy(s->vram_col + at, d, (size_t)n);
        s->stats.col_bytes += (unsigned)n;
    } else {
        memcpy(d, s->want_pat + at, (size_t)n);
        memcpy(s->vram_pat + at, d, (size_t)n);
        s->stats.pat_bytes += (unsigned)n;
    }
    s->stats.runs++;
}

// what's on screen written again as it is
static void refresh_run(arc_screen_t *s, arc_list_t *l, int n) {
    const unsigned at = s->refresh_at;
    const bool colour = at >= ARC_BYTES;
    const unsigned a = colour ? at - ARC_BYTES : at;
    if (a + (unsigned)n > ARC_BYTES) n = (int)(ARC_BYTES - a);
    arc_list_run_bytes(l, (uint16_t)((colour ? ARC_COLOURS : ARC_PATTERNS) + a), (colour ? s->vram_col : s->vram_pat) + a, n);
    s->refresh_at = (uint16_t)((at + (unsigned)n) % (2 * ARC_BYTES));
    s->stats.refreshed += (unsigned)n;
}

// the name tables: name i at place i in each third (they never change)
static void names_run(arc_screen_t *s, arc_list_t *l, int n) {
    const int left = 768 - s->names_at;
    if (n > left) n = left;
    uint8_t *d = arc_list_run(l, (uint16_t)(ARC_NAMES + s->names_at), n);
    for (int k = 0; k < n; k++) d[k] = (uint8_t)(s->names_at + k);
    s->names_at = (uint16_t)(s->names_at + n);
    if (s->names_at == 768) s->names_done = true;
}

// ---- a plain list ----------------------------------------------------------------------
size_t arc_screen_plain_list(arc_screen_t *s, uint8_t *out, const uint8_t *psg, int npsg) {
    arc_list_t l;
    arc_list_plain(&l, out);
    s->stats.plain_lists++;
    if (s->resync) {
        // after lists back to back: the first doesn't start in the blank, so
        // it's its sound and nothing else, and ends soon enough for the
        // console to wait for the next frame; the second keeps its writes
        // out of the blank part too
        arc_list_end_blank(&l);
        if (npsg > 0) arc_list_psg(&l, psg, npsg);
        if (s->resync-- == 2) return arc_list_end(&l);
    } else if (npsg > 0) {
        arc_list_psg(&l, psg, npsg);
    }
    while (!s->names_done) {
        const int n = arc_list_room(&l);
        if (n < 16 && l.vblank) {
            arc_list_end_blank(&l);
            continue;
        }
        if (n < 1) break;
        names_run(s, &l, n);
    }
    bool colour;
    unsigned at;
    int m;
    while (s->names_done && next_run(s, &colour, &at, &m, 255)) {
        const int n = arc_list_room(&l);
        if (n < m && l.vblank) {
            if (n >= 8) put_run(s, &l, colour, at, n);
            arc_list_end_blank(&l);
            continue;
        }
        if (n < 1) break;
        put_run(s, &l, colour, at, n < m ? n : m);
    }
    for (int k = 0; k < 2 && s->names_done; k++) {
        const int n = arc_list_room(&l);
        if (n < 32) break;
        refresh_run(s, &l, n);
    }
    if (!s->dirty) s->stats.settled++;
    const size_t len = arc_list_end(&l);
    if (l.t > s->stats.t_max) s->stats.t_max = l.t;
    return len;
}

// ---- a back-to-back list with samples ----------------------------------------------------
// the time until `until` filled with runs: the changes, or what's there again
ARC_HOT static void fill(arc_screen_t *s, arc_list_t *l, uint32_t until) {
    const int avail = (int)until - (int)l->t;
    if (avail < ARC_RUN_T + ARC_BYTE_T) return;
    int n = (avail - ARC_RUN_T) / ARC_BYTE_T;
    if (n > 255) n = 255;
    if (!s->names_done) {
        names_run(s, l, n);
        return;
    }
    bool colour;
    unsigned at;
    int m;
    if (!next_run(s, &colour, &at, &m, 1)) {
        if (s->refresh_at % ARC_BYTES + (unsigned)n > ARC_BYTES) s->refresh_at = (uint16_t)(s->refresh_at / ARC_BYTES * ARC_BYTES);
        refresh_run(s, l, n);
        return;
    }
    if (at + (unsigned)n > ARC_BYTES) at = ARC_BYTES - (unsigned)n;
    put_run(s, l, colour, at, n);
}

ARC_HOT size_t arc_screen_pcm_list(arc_screen_t *s, uint8_t *out, const arc_pcm_t *p) {
    arc_list_t l;
    arc_list_b2b(&l, out);
    s->stats.pcm_lists++;
    int taken = 0;
    for (int k = 0; k < ARC_PCM_N; k++) {
        uint8_t b[12];
        int n = arc_pcm_bytes(p, k, b, &taken);
        if (k + 1 == ARC_PCM_N) {
            arc_list_psg(&l, b, n);
            break;
        }
        const uint32_t until = arc_pcm_at(k + 1);
        const int avail = (int)until - (int)l.t - (ARC_PSG_T + ARC_PSG_BYTE_T * n);
        // a short run of changes (up to 2 bytes) as a run of its own, if
        // there's room for it and a run to fill the rest
        bool colour = false;
        unsigned at = 0;
        int m = 0;
        const bool two = s->names_done && next_run(s, &colour, &at, &m, 7) && m <= 2 &&
                         avail >= 2 * ARC_RUN_T + ARC_BYTE_T * (m + 2);
        for (int r = arc_pcm_align(avail, two ? 2 : 1, two ? m + 1 : 1); r > 0; r--) b[n++] = p->s[k][p->ns - 1];
        arc_list_psg(&l, b, n);
        if (two) put_run(s, &l, colour, at, m);
        fill(s, &l, until);
    }
    s->resync = 2;
    if (!s->dirty) s->stats.settled++;
    return arc_list_end(&l);
}
