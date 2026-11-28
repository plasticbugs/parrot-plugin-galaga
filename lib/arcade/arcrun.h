// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Parrot Cart contributors
//
// arcrun.h -- an arcade plugin's loop, a list at a time: how far to run the
// board for each list, which of its VBLANKs to make the picture from, the
// lists the console ran again, and the coin switch. Part of lib/arcade
// (README.md there). From the cart's Time Pilot, Mappy and Popeye plugins
// (tprun.c, mprun.c, main.c).
//
// Each list runs the board for the list's time (ARC_PCM_PERIOD_T of the
// console's cycles, 16.86 ms, a little more than most boards' frame), to a
// cycle count kept from the start so nothing drifts. The list's samples
// are taken `lead` cycles behind the board, so the sound chip's writes for
// them are always made. The picture is the board at the last VBLANK in the
// list's time, kept at each VBLANK for the list it belongs to (a run can
// pass the next list's VBLANK too, and that one is kept for the next
// list). About one board frame in a hundred is never shown.
//
// A picture is made only when the console has had the last one's bytes,
// or `skip` lists have gone by: a picture that needs more than a list can
// carry is sent over the lists it takes, and the game runs on at its own
// speed meanwhile.
//
//   arc_run_t run;
//   arc_run_start(&run, board_time(), ARC_CYCLES_Q16(BOARD_HZ), 2600, 4);
//   // at the board's VBLANK:  keep[arc_run_vblank(&run, board_time())] = the board's picture state;
//   for (;;) {                                   // a list
//       board_run_to(arc_run_next(&run));
//       int k = arc_run_picture(&run, screen.dirty);
//       if (k >= 0) draw(&screen, &keep[k]);
//       ... the samples, then arc_screen_pcm_list
//   }
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint64_t cycles_q16;                // the board's cycles in a list, << 16 (ARC_CYCLES_Q16)
    uint32_t lead;                      // the sound's distance behind the board, in its cycles
    uint8_t skip;                       // a picture at least every this many lists
    uint64_t start;                     // the board's time at the start
    uint64_t target;                    // the cycle this list runs the board to
    uint32_t lists;                     // since the start
    uint32_t pictures;                  // pictures made
    uint32_t waited;                    // lists that made none (the console still busy with the last)
    uint8_t since;                      // lists since the last picture
    uint8_t cur;                        // the VBLANK slot for this list
    bool have[2];                       // a VBLANK was kept in the slot
} arc_run_t;

// now: the board's time (its main CPU's cycles) once it's started
static inline void arc_run_start(arc_run_t *r, uint64_t now, uint64_t cycles_q16, uint32_t lead, uint8_t skip) {
    *r = (arc_run_t){0};
    r->cycles_q16 = cycles_q16;
    r->lead = lead;
    r->skip = skip ? skip : 1;
    r->start = now;
    r->target = now;
}

// at each of the board's VBLANKs (now: its time): the slot, 0 or 1, to
// keep what the picture is made from in
static inline int arc_run_vblank(arc_run_t *r, uint64_t now) {
    const int k = r->cur ^ (now + r->lead > r->target);
    r->have[k] = true;
    return k;
}

// a new list: the cycle to run the board to
static inline uint64_t arc_run_next(arc_run_t *r) {
    r->lists++;
    r->target = r->start + ((uint64_t)r->lists * r->cycles_q16 >> 16) + r->lead;
    if (r->have[r->cur ^ 1]) r->cur ^= 1;       // the last run passed this list's VBLANK
    return r->target;
}

// after the board's run: the slot to make this list's picture from, or -1
// (no VBLANK in the list's time, or the console is busy with the last
// picture: busy is arc_screen_t's dirty)
static inline int arc_run_picture(arc_run_t *r, bool busy) {
    if (r->since < 255) r->since++;
    if (!r->have[r->cur]) return -1;
    r->have[r->cur] = false;
    if (busy && r->since < r->skip) {
        r->waited++;
        return -1;
    }
    r->pictures++;
    r->since = 0;
    return r->cur;
}

// ---- lists the console ran again ---------------------------------------------------------
// When the next list isn't there in time, the console runs the last one
// again and its sound repeats: a "late" list. The SDK has no count of
// them, but cvf_frames() counts every list the console starts, a repeat
// too, and cvf_waiting() says whether the last list published is still
// waiting to start. Count the lists published from the start of the
// game's loop, and the difference is the lists run again:
//
//   arc_late_t late;
//   arc_late_start(&late, cvf_frames(), cvf_waiting());     // before the loop's first list
//   ... cvf_publish(list, n) succeeded: arc_late_published(&late);
//   ... arc_late(&late, cvf_frames(), cvf_waiting())         // for the note
//
// (A list published is started once, unless it's run again; the one still
// waiting hasn't been, and nor had the one waiting at the start, if any.)
typedef struct {
    uint32_t frames0;                   // cvf_frames() at the start
    uint32_t published;                 // lists published since
    bool waiting0;                      // one was waiting at the start
} arc_late_t;
static inline void arc_late_start(arc_late_t *l, uint32_t frames, bool waiting) {
    l->frames0 = frames;
    l->published = 0;
    l->waiting0 = waiting;
}
static inline void arc_late_published(arc_late_t *l) { l->published++; }
static inline uint32_t arc_late(const arc_late_t *l, uint32_t frames, bool waiting) {
    const uint32_t ran = frames - l->frames0, started = l->published + l->waiting0 - waiting;
    return ran > started ? ran - started : 0;
}

// ---- the coin switch ---------------------------------------------------------------------
// One coin a press: the switch closed for 6 lists, then open for 3 before
// the next, so two quick presses are two coins (up to 2 waiting). Once a
// list, with the coin key (keypad * or #, a pad's minus: porting.md,
// "Arcade games"); true while the switch is closed.
typedef struct {
    bool held;
    uint8_t owed, down, up;
} arc_coin_t;
static inline bool arc_coin(arc_coin_t *c, bool key) {
    if (key && !c->held && c->owed < 2) c->owed++;
    c->held = key;
    if (!c->down && !c->up && c->owed) {
        c->owed--;
        c->down = 6;
    }
    const bool closed = c->down > 0;
    if (c->down) {
        if (!--c->down) c->up = 3;
    } else if (c->up) {
        c->up--;
    }
    return closed;
}
