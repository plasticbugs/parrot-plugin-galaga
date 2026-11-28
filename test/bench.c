// SPDX-License-Identifier: BSD-3-Clause
// test/bench.c -- Galaga's lists without the cart, for tools/armcount
// (docs/testing.md, "Fast enough on the cart"): the ROMs from the user's
// galaga.zip (--load bench_data=galaga.zip), then play_list() a list at a
// time with a game played by a script: a coin at list 1000, one player at
// 1100, then fire 1 list in 3 and the ship swaying left and right.
//
//   tools/armcount/build.sh /tmp/gg-bench.elf test/bench.c src/ggroms.c lib/arcade/arcroms.c \
//       lib/arcade/arcdac.c lib/resnet/resnet.c sdk/firmware/revc/sdk/swzip.c sdk/firmware/revc/sdk/cvscale.c \
//       --hot src/play.c src/gg.c src/ggsnd.c src/ggvid.c lib/wsg/wsg.c lib/arcade/arcscreen.c \
//       lib/arcade/arclist.c -- -Isrc -Isdk/firmware/revc/sdplayer -DZ80_NO_TRACE=1
//   ~/armcount-venv/bin/python3 tools/armcount/armcount.py /tmp/gg-bench.elf \
//       --load bench_data=galaga.zip --lists 2400 --from 2
//
// Count from list 2 (list 1 also holds the ROMs' loading and play_start,
// which the cart does before its first list): the power-on test and the
// attract mode are as dear as play.
// play_us() is bench_us() here, so the picture is drawn a part at a time
// as on the cart.
//
// On the Mac (tools/armcount/host.sh, the same files): BENCH_ZIP=galaga.zip
// BENCH_LISTS=2400 /tmp/gg-bench
#include <stdint.h>
#include <string.h>

#include "arcade/arclist.h"
#include "arcade/arcroms.h"
#include "benchclock.h"
#include "gg.h"
#include "ggroms.h"
#include "play.h"

uint8_t bench_data[160 * 1024];         // the user's galaga.zip (about 24 KB)
static uint8_t list[16384];
uint32_t play_us(void) { return bench_us(); }
static uint32_t lists;

static void bench_list(void) {
    const uint32_t n = ++lists;
    play_in_t in = {0};
    in.coin = n >= 1000 && n < 1004;
    in.start1 = n >= 1100 && n < 1104;
    if (n >= 1200) {
        in.fire = n % 3 == 0;
        const uint32_t ph = (n / 47) % 6;
        in.left = ph < 2;
        in.right = ph == 3 || ph == 4;
    }
    play_list(list, &in);
}

#ifdef BENCH_HOST
#include <stdio.h>
#include <stdlib.h>
void bench_mark(void) {
    static uint32_t limit, t0;
    if (!limit) {
        const char *n = getenv("BENCH_LISTS");
        limit = n && atoi(n) > 0 ? (uint32_t)atoi(n) : 600;
        t0 = bench_us();
    }
    if (getenv("BENCH_STATS") && lists % 300 == 0) {
        // the last 300 lists: pictures, and the bytes and runs sent a picture
        static arc_screen_stats_t was;
        static uint32_t pics;
        const arc_screen_stats_t *st = &play_screen.stats;
        const uint32_t np = play_run.pictures - pics;
        printf("lists %5u: %3u pictures, %5.0f bytes and %4.0f runs a picture, %u settled\n", (unsigned)lists, (unsigned)np,
               np ? (double)(st->pat_bytes + st->col_bytes - was.pat_bytes - was.col_bytes) / np : 0.0,
               np ? (double)(st->runs - was.runs) / np : 0.0, (unsigned)(st->settled - was.settled));
        was = *st;
        pics = play_run.pictures;
    }
    if (getenv("BENCH_HUD") && lists % (uint32_t)atoi(getenv("BENCH_HUD")) == 0) {
        // the margins as the game's character codes (.. a space)
        printf("list %u\n", (unsigned)lists);
        for (int y = 0; y < 24; y++) {
            printf("  %2d ", y);
            for (int x = 0; x < 32; x++) {
                const int c = play_hud_cell(y, x) & 0x7f;
                if (x >= 6 && x < 27) { if (x == 6) printf("| ... | "); continue; }
                if (c == 0x24) printf(".. ");
                else printf("%02x ", c);
            }
            printf("\n");
        }
    }
    if (getenv("BENCH_HASH") && lists % (uint32_t)atoi(getenv("BENCH_HASH")) == 0) {
        // the picture wanted, as a hash (two builds' pictures compared)
        static uint8_t px[ARC_W * ARC_H];
        arc_screen_wanted(&play_screen, px);
        uint32_t h = 2166136261u;
        for (unsigned i = 0; i < sizeof px; i++) h = (h ^ px[i]) * 16777619u;
        printf("list %u picture %u: %08x\n", (unsigned)lists, (unsigned)play_run.pictures, (unsigned)h);
    }
    if (lists >= limit) {
        printf("%u lists in %u ms on this computer; %u pictures, %u coins\n", (unsigned)lists,
               (unsigned)((bench_us() - t0) / 1000), (unsigned)play_run.pictures, (unsigned)play_coins);
        exit(0);
    }
}
#else
void __attribute__((noinline)) bench_mark(void) { __asm volatile("" ::: "memory"); }
#endif

int main(void) {
#ifdef BENCH_HOST
    // on the computer, the zip from BENCH_ZIP
    const char *zip = getenv("BENCH_ZIP");
    FILE *f = zip ? fopen(zip, "rb") : NULL;
    if (!f) {
        fprintf(stderr, "bench: BENCH_ZIP=galaga.zip\n");
        return 1;
    }
    fread(bench_data, 1, sizeof bench_data, f);
    fclose(f);
#endif
    const uint32_t size = arc_zip_size(bench_data, sizeof bench_data);
    if (arc_roms_take_mem(bench_data, size, gg_roms, GG_NROMS, 0, play_scratch, sizeof play_scratch) != ARC_ROMS_ALL(GG_NROMS))
        return 1;
    play_start();
    for (;;) {
        bench_list();
        bench_mark();
    }
}

#ifndef BENCH_HOST
extern uint32_t __stack_top;
void __attribute__((naked, noreturn)) _start(void) { __asm volatile("ldr sp, =__stack_top\n bl main\n b ."); }
void *_sbrk(int n) {
    (void)n;
    return (void *)-1;
}
#endif
