// SPDX-License-Identifier: BSD-3-Clause
// test/gg/gg_host.c -- the board model (src/gg*.c) on the Mac, writing what
// the kit's tools/mame-compare/dump.lua writes in MAME with test/gg/galaga.desc,
// so compare.py can put the two side by side. Not for the cart.
//
//   gg_host ROMS.ZIP OUT [-frames N] [-pixevery K] [-script FILE] [-prev 0|1]
//           [-s16 FILE] [-mame48 FILE] [-bot FILE] [-trace CPU FROM TO FILE] [-dsw A B]
//
// OUT gets model.dump, model.pix (+ model.rot) and model.taps. -s16 writes
// the cart's samples (int16, the lists' rate), -mame48 MAME's mix at 48 kHz
// as float. -bot plays a game (coin, start, then fire and move) and writes
// its inputs as a script for MAME. -trace writes CPU's instructions from
// frame FROM to TO as mame-trace.sh's lines (PC, then registers). -dsw sets
// the DIP switches, DSWA and DSWB in hex as MAME's ports read them (MAME's
// defaults: f7 97); test/gg/dips.sh gives MAME the same through a cfg file.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "arcade/arclist.h"
#include "arcade/arcroms.h"
#include "gg.h"
#include "ggroms.h"
#include "ggsnd.h"
#include "ggvid.h"
#include "mame_compare.h"

static FILE *dump, *pixf, *tapf, *s16f, *m48f, *botf, *trf;
static uint32_t pixevery = 60;
static int prev_pic = 1;
static mc_script_t script;
static int script_at;
static unsigned held0, held1;           // pressed = 1
static gg_pic_t last_pic;
static int have_last;
static int trace_cpu = -1, prof;
static uint64_t prof_cyc[3][0x10000], prof_last[3];
static uint16_t prof_pc[3];
static uint32_t trace_from, trace_to;

static void apply(const char *name, unsigned v) {
    if (!strcmp(name, "coin")) held1 = mc_apply(held1, 0x10, v);
    else if (!strcmp(name, "start")) held1 = mc_apply(held1, 0x0c, v);
    else if (!strcmp(name, "fire")) held1 = mc_apply(held1, 0x01, v);
    else if (!strcmp(name, "stick")) held0 = mc_apply(held0, 0x0a, v);
    else if (!strcmp(name, ":IN0")) held0 = v;
    else if (!strcmp(name, ":IN1")) held1 = v;
    else fprintf(stderr, "gg_host: input %s?\n", name);
    gg_in0 = (uint8_t)~held0;
    gg_in1 = (uint8_t)~held1;
}

static void put_pic(uint32_t n, const gg_pic_t *p) {
    static uint8_t pens[288 * 224];
    static uint32_t rgb[288 * 224];
    ggvid_landscape(p, pens);
    for (int i = 0; i < 288 * 224; i++) rgb[i] = ggvid_rgb[pens[i]];
    mc_pix(pixf, n, 288, 224, rgb);
}

// the bot: a coin at 1300 (after the power-on test, which ends at about
// frame 860), start at 1400, then fire 1 frame in 3 for 5 and sway
static void bot(uint32_t n) {
    static unsigned last0 = 0, last1 = 0;
    unsigned in0 = 0, in1 = 0;
    if (n >= 1300 && n < 1306) in1 |= 0x10;
    if (n >= 1400 && n < 1406) in1 |= 0x04;
    if (n > 1500) {
        if ((n / 5) % 3 == 0) in1 |= 0x01;
        const uint32_t ph = (n / 47) % 6;
        if (ph == 0 || ph == 1) in0 |= 0x08;
        else if (ph == 3 || ph == 4) in0 |= 0x02;
    }
    if (in0 != last0) fprintf(botf, "%u :IN0 %x\n", n, in0);
    if (in1 != last1) fprintf(botf, "%u :IN1 %x\n", n, in1);
    if (in0 != last0) apply(":IN0", in0);
    if (in1 != last1) apply(":IN1", in1);
    last0 = in0;
    last1 = in1;
}

static void on_vblank(const gg_pic_t *p) {
    const uint32_t n = gg_frames;
    if (pixf && n % pixevery == 0) {
        if (prev_pic) {
            if (have_last) put_pic(n, &last_pic);
            else put_pic(n, p);
        } else {
            put_pic(n, p);
        }
    }
    last_pic = *p;
    have_last = 1;
    if (dump) {
        mc_begin(dump, "GGFR", n);
        mc_bytes(dump, gg_ram(0), 0x800);
        mc_bytes(dump, gg_ram(1), 0x400);
        mc_bytes(dump, gg_ram(2), 0x400);
        mc_bytes(dump, gg_ram(3), 0x400);
        for (int c = 0; c < 3; c++) {
            gg_z80r_t r;
            gg_z80_regs(c, &r);
            const uint16_t v[8] = {r.pc, r.sp, r.af, r.bc, r.de, r.hl, r.ix, r.iy};
            for (int i = 0; i < 8; i++) mc_u16(dump, v[i]);
        }
        for (int m = 0; m < 2; m++) {
            gg_mcur_t r;
            gg_mcu_regs(m, &r);
            const uint8_t v[8] = {r.pc, r.pa, r.a, r.x, r.y, r.pio, r.th, r.tl};
            for (int i = 0; i < 8; i++) mc_u8(dump, v[i]);
        }
    }
    // the script's events for this frame: the game reads them from the next
    while (script_at < script.n && script.ev[script_at].frame <= n) {
        if (script.ev[script_at].frame == n) apply(script.ev[script_at].name, script.ev[script_at].value);
        script_at++;
    }
    if (botf) bot(n);
}

static void on_tap(const char *name, unsigned addr, unsigned data, uint32_t sec, int64_t attos) {
    mc_tap(tapf, name, gg_frames, addr, data, sec, attos);
}

// mame-trace.sh's line for a Z80: "PC: AF BC DE HL IX IY SP cycles" is
// trace.lua's; here the part before the colon, then the registers
static void on_trace(int cpu) {
    if (prof) {
        const uint64_t t = gg_cpu_total(cpu);
        if (t >= prof_last[cpu]) prof_cyc[cpu][prof_pc[cpu]] += t - prof_last[cpu];
        prof_last[cpu] = t;
        gg_z80r_t r;
        gg_z80_regs(cpu, &r);
        prof_pc[cpu] = r.pc;
        if (!trf) return;
    }
    if (cpu != trace_cpu || gg_frames < trace_from || gg_frames >= trace_to) return;
    gg_z80r_t r;
    gg_z80_regs(cpu, &r);
    fprintf(trf, "%04X: AF=%04X BC=%04X DE=%04X HL=%04X IX=%04X IY=%04X SP=%04X %llu\n", r.pc, r.af, r.bc, r.de, r.hl, r.ix,
            r.iy, r.sp, (unsigned long long)gg_cpu_total(cpu));
}

static uint8_t zipbuf[1 << 20], scratch[1 << 17];

int main(int argc, char **argv) {
    if (argc < 3) {
        fprintf(stderr, "usage: gg_host ROMS.ZIP OUT [-frames N] [-pixevery K] [-script FILE] [-prev 0|1] [-s16 FILE] "
                        "[-mame48 FILE] [-bot FILE] [-trace CPU FROM TO FILE] [-dsw A B]\n");
        return 2;
    }
    const char *zip = argv[1], *out = argv[2];
    uint32_t frames = 3600;
    const char *script_path = NULL;
    for (int i = 3; i < argc; i++) {
        if (!strcmp(argv[i], "-frames") && i + 1 < argc) frames = (uint32_t)atoi(argv[++i]);
        else if (!strcmp(argv[i], "-pixevery") && i + 1 < argc) pixevery = (uint32_t)atoi(argv[++i]);
        else if (!strcmp(argv[i], "-script") && i + 1 < argc) script_path = argv[++i];
        else if (!strcmp(argv[i], "-prev") && i + 1 < argc) prev_pic = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-s16") && i + 1 < argc) s16f = fopen(argv[++i], "wb");
        else if (!strcmp(argv[i], "-mame48") && i + 1 < argc) m48f = fopen(argv[++i], "wb");
        else if (!strcmp(argv[i], "-bot") && i + 1 < argc) botf = fopen(argv[++i], "w");
        else if (!strcmp(argv[i], "-prof")) prof = 1;
        else if (!strcmp(argv[i], "-dsw") && i + 2 < argc) {
            gg_dswa = (uint8_t)strtoul(argv[++i], NULL, 16);
            gg_dswb = (uint8_t)strtoul(argv[++i], NULL, 16);
        }
        else if (!strcmp(argv[i], "-trace") && i + 4 < argc) {
            trace_cpu = atoi(argv[++i]);
            trace_from = (uint32_t)atoi(argv[++i]);
            trace_to = (uint32_t)atoi(argv[++i]);
            trf = fopen(argv[++i], "w");
        } else {
            fprintf(stderr, "gg_host: %s?\n", argv[i]);
            return 2;
        }
    }
    if (s16f && m48f) {
        fprintf(stderr, "gg_host: -s16 or -mame48, not both (each takes the sound's queues)\n");
        return 2;
    }
    FILE *z = fopen(zip, "rb");
    if (!z) { perror(zip); return 1; }
    const size_t zn = fread(zipbuf, 1, sizeof zipbuf, z);
    fclose(z);
    const uint32_t found = arc_roms_take_mem(zipbuf, (uint32_t)zn, gg_roms, GG_NROMS, 0, scratch, sizeof scratch);
    if (found != ARC_ROMS_ALL(GG_NROMS)) {
        const char *first;
        const int missing = arc_roms_missing(gg_roms, GG_NROMS, found, &first);
        fprintf(stderr, "gg_host: %d ROMs missing, the first %s\n", missing, first);
        return 1;
    }
    if (mc_script_load(script_path, &script) != 0) { perror(script_path); return 1; }
    char path[1024];
    snprintf(path, sizeof path, "%s/model.dump", out);
    dump = fopen(path, "wb");
    snprintf(path, sizeof path, "%s/model.pix", out);
    pixf = fopen(path, "wb");
    mc_pix_rot(path, 90, 0, 0);
    snprintf(path, sizeof path, "%s/model.taps", out);
    tapf = fopen(path, "w");
    if (!dump || !pixf || !tapf) { perror(out); return 1; }

    gg_vblank_hook = on_vblank;
    gg_tap_hook = on_tap;
    if (trf || prof) gg_trace_hook = on_trace;
    gg_init();
    ggvid_init();
    // the cart's samples: ARC_PCM_N a list, ARC_PCM_PERIOD_T console cycles a list
    const uint64_t list_q16 = ARC_CYCLES_Q16(GG_MAIN_HZ), lead = 2600;
    ggsnd_pcm_init((uint64_t)ggsnd_wsg.rate * ARC_PCM_PERIOD_T, (uint64_t)ARC_PCM_N * ARC_CONSOLE_HZ,
                   (float)ARC_PCM_N * ARC_CONSOLE_HZ / ARC_PCM_PERIOD_T, 120000.0f);   // play.c's PLAY_GAIN
    uint64_t lists = 0, m48 = 0;
    while (gg_frames < frames) {
        gg_run_frame();
        const uint64_t t = gg_time();
        if (s16f)
            while (t >= ((lists + 1) * list_q16 >> 16) + lead) {
                int16_t s[ARC_PCM_N];
                ggsnd_pcm(s, ARC_PCM_N);
                fwrite(s, sizeof s[0], ARC_PCM_N, s16f);
                lists++;
            }
        if (m48f) {
            const uint64_t want = (t > lead ? t - lead : 0) * GGSND_DISC_HZ / GG_MAIN_HZ;
            static float buf[4096];
            while (m48 < want) {
                const int n = want - m48 > 4096 ? 4096 : (int)(want - m48);
                ggsnd_mame48(buf, n);
                fwrite(buf, sizeof buf[0], (size_t)n, m48f);
                m48 += (uint64_t)n;
            }
        }
    }
#ifdef GG_COUNT
    {
        extern uint64_t gg_count_runs[5], gg_count_cycles[5];
        extern uint32_t gg_idle_turns[3];
        for (int d = 0; d < 5; d++)
            fprintf(stderr, "CPU %d: %.1f runs a frame, %.0f cycles asked a run\n", d, (double)gg_count_runs[d] / gg_frames,
                    gg_count_runs[d] ? (double)gg_count_cycles[d] / gg_count_runs[d] : 0.0);
        extern uint32_t gg_count_mcu_pc[2][0x400];
        for (int m = 0; m < 2; m++) {
            uint64_t all = 0;
            for (int a = 0; a < 0x400; a++) all += gg_count_mcu_pc[m][a];
            fprintf(stderr, "%s: %.0f instructions a frame;", m ? "54XX" : "51XX", (double)all / gg_frames);
            if (getenv("GG_MCU_MAP")) {
                FILE *f = fopen(getenv("GG_MCU_MAP"), m ? "a" : "w");
                for (int a = 0; a < 0x400; a++)
                    if (gg_count_mcu_pc[m][a]) fprintf(f, "%d %03X %.3f\n", m, a, 100.0 * gg_count_mcu_pc[m][a] / all);
                fclose(f);
            }
            for (int k = 0; k < 8; k++) {
                int best = 0;
                for (int a = 1; a < 0x400; a++)
                    if (gg_count_mcu_pc[m][a] > gg_count_mcu_pc[m][best]) best = a;
                fprintf(stderr, " %03X %.1f%%", best, 100.0 * gg_count_mcu_pc[m][best] / all);
                gg_count_mcu_pc[m][best] = 0;
            }
            fprintf(stderr, "\n");
        }
        extern uint32_t gg_mcu_idle_turns, gg_ldir_bytes, ggsnd_still;
        fprintf(stderr, "discrete samples still: %.1f%%\n", 100.0 * ggsnd_still / ((double)gg_frames * 800.0));
        fprintf(stderr, "LDIR bytes copied at once a frame: %.0f\n", (double)gg_ldir_bytes / gg_frames);
        fprintf(stderr, "idle turns a frame: %.0f %.0f %.0f, 51XX %.0f\n", (double)gg_idle_turns[0] / gg_frames,
                (double)gg_idle_turns[1] / gg_frames, (double)gg_idle_turns[2] / gg_frames, (double)gg_mcu_idle_turns / gg_frames);
    }
#endif
    if (prof) {
        // each CPU's cycles by the instruction's address (an instruction's
        // time includes any interrupt taken after it), the top 12
        for (int c = 0; c < 3; c++) {
            uint64_t all = 0;
            for (int a = 0; a < 0x10000; a++) all += prof_cyc[c][a];
            fprintf(stderr, "CPU %d: %llu cycles\n", c, (unsigned long long)all);
            for (int k = 0; k < 12; k++) {
                int best = 0;
                for (int a = 1; a < 0x10000; a++)
                    if (prof_cyc[c][a] > prof_cyc[c][best]) best = a;
                if (!prof_cyc[c][best]) break;
                fprintf(stderr, "  %04X %5.1f%%\n", best, 100.0 * prof_cyc[c][best] / all);
                prof_cyc[c][best] = 0;
            }
        }
    }
    fclose(dump);
    fclose(pixf);
    fclose(tapf);
    if (s16f) fclose(s16f);
    if (m48f) fclose(m48f);
    if (botf) fclose(botf);
    if (trf) fclose(trf);
    fprintf(stderr, "gg_host: %u frames; watchdog %u, flipped %u, serial %u (%u bad); WSG queue max %u late %u dropped %u; 54XX %u changes, late %u, dropped %u\n",
            gg_frames, gg_stats.watchdog, gg_stats.flip_frames, gg_stats.serial, gg_stats.serial_bad, ggsnd_wsg.queue_max, ggsnd_wsg.late,
            ggsnd_wsg.dropped, ggsnd_stats.events, ggsnd_stats.late, ggsnd_stats.dropped);
    return 0;
}
