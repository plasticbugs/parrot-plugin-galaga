// SPDX-License-Identifier: BSD-3-Clause
// ggsnd.c -- Galaga's sound (ggsnd.h): lib/wsg for the WSG, and MAME
// 0.288's galaga_discrete for the 54XX, stepped at MAME's 48 kHz.
//
// The discrete nodes follow MAME's disc_mth.hxx (DST_DAC_R1, DST_MIXER;
// K.Wilkins, Derrick Renaud) and disc_flt.hxx (DST_OP_AMP_FILT,
// calculate_filter2_coefficients; K.Wilkins), with galaga_a.cpp's values
// (Derrick Renaud), BSD-3-Clause. The filters run
// in single precision on the cart (MAME's are double).
#include "ggsnd.h"

#include <math.h>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#include <stddef.h>
#include <string.h>

#ifndef GGSND_HOT
#if defined(__arm__)
#define GGSND_HOT __attribute__((section(".time_critical.ggsnd")))   // (in RAM either way: porting.md)
#else
#define GGSND_HOT
#endif
#endif

wsg_t ggsnd_wsg;
ggsnd_stats_t ggsnd_stats;

// ---- the 54XX's changes, waiting to be made into sound ---------------------------------
#ifndef GGSND_QUEUE
#define GGSND_QUEUE 2048                // a power of 2
#endif
static uint32_t q_at[GGSND_QUEUE];      // the first sample it sounds in (low 32 bits)
static uint8_t q_cv[GGSND_QUEUE];       // channel << 4 | value
static uint32_t q_head, q_tail;
uint8_t ggsnd_last_in[3];               // the discrete inputs as written (MAME's m_data)

// ---- the discrete circuit ----------------------------------------------------------------
typedef struct {
    float a1, a2, b0, b1, b2;           // the band pass (gain folded in)
    float x1, x2, y1, y2;
    float in_k;                         // rTotal / r1: the input's Millman factor
} bp_t;
_Static_assert(offsetof(bp_t, y2) == offsetof(bp_t, x1) + 3 * sizeof(float), "bp_t: x1 to y2 in a row");
static float dac_v[16];                 // DST_DAC_R1: the ladder's voltage for each value
static bp_t bp[3];                      // CHANL1 (data 2), CHANL2 (data 1), CHANL3 (data 0)
static float mix_r_inv[3];
static float cap_amp, exp_c_amp;
static uint8_t in_now[3];               // the inputs as the circuit has them at `pos`
static uint64_t pos;                    // the next discrete sample to make
// Still: the last sample left every filter as it found it, with the inputs
// the same, so each sample until an input changes is that one again (the
// same sums of the same numbers). The circuit is still most of the time
// between the 54XX's sounds.
static bool still;
#ifndef GGSND_NO_STILL
static float still_out;
#endif
uint32_t ggsnd_still;                   // samples made still (for the tests)
#define V_REF 2.0f                      // 5 V x 2.2k / (3.3k + 2.2k)
#define V_P 3.5f                        // vP less OP_AMP_VP_RAIL_OFFSET
#define MIX_RF 3300.0f
#define MIX_GAIN 40800.0f
#define DISC_TO_MAME (0.90f * MIX_GAIN / 32768.0f)   // DISCRETE_OUTPUT's 1/32768, then the route's 0.90

static void bp_setup(bp_t *f, double r1, double r3, double rf, double c1, double c2) {
    const double sr = GGSND_DISC_HZ;
    const double rt = 1.0 / (1.0 / r1 + 1.0 / r3);
    const double fc = 1.0 / (2 * M_PI * sqrt(rt * rf * c1 * c2));
    const double d = (c1 + c2) / sqrt(rf / rt * c1 * c2);
    const double gain = -rf / rt * c2 / (c1 + c2);
    const double two_over_t = 2 * sr, t2 = two_over_t * two_over_t;
    const double wc = sr * 2.0 * tan(M_PI * fc / sr);
    const double den = t2 + d * wc * two_over_t + wc * wc;
    f->a1 = (float)(2.0 * (-t2 + wc * wc) / den);
    f->a2 = (float)((t2 - d * wc * two_over_t + wc * wc) / den);
    const double b0 = d * wc * two_over_t / den;
    f->b0 = (float)(b0 * gain);
    f->b1 = 0.0f;
    f->b2 = (float)(-b0 * gain);
    f->x1 = f->x2 = f->y1 = f->y2 = 0.0f;
    f->in_k = (float)(rt / r1);
}

static void disc_reset(void) {
    static const double r[4] = {47e3, 22e3, 10e3, 4.7e3};
    double rdac = 0;
    for (int b = 0; b < 4; b++) rdac += 1.0 / r[b];
    rdac = 1.0 / rdac;
    for (int i = 0; i < 16; i++) {
        double cur = 0;
        for (int b = 0; b < 4; b++)
            if ((i >> b) & 1) cur += 4.0 / r[b];   // v_on 4 V
        dac_v[i] = (float)(cur * rdac);
    }
    bp_setup(&bp[0], rdac + 100e3, 22e3, 220e3, 0.001e-6, 0.001e-6);
    bp_setup(&bp[1], rdac + 47e3, 10e3, 150e3, 0.01e-6, 0.01e-6);
    bp_setup(&bp[2], rdac + 150e3, 22e3, 470e3, 0.01e-6, 0.01e-6);
    mix_r_inv[0] = 1.0f / 33e3f;
    mix_r_inv[1] = 1.0f / 33e3f;
    mix_r_inv[2] = 1.0f / 10e3f;
    cap_amp = 0.0f;
    exp_c_amp = (float)(1.0 - exp(-(1.0 / GGSND_DISC_HZ) / (100e3 * 0.1e-6)));
    memset(in_now, 0, sizeof in_now);
    memset(ggsnd_last_in, 0, sizeof ggsnd_last_in);
    still = false;
    pos = 0;
}

static inline GGSND_HOT float bp_step(bp_t *f, float vin) {
    const float v = (vin - V_REF) * f->in_k;
    float out = -f->a1 * f->y1 - f->a2 * f->y2 + f->b0 * v + f->b1 * f->x1 + f->b2 * f->x2 + V_REF;
    f->x2 = f->x1;
    f->x1 = v;
    f->y2 = f->y1;
    if (out > V_P) out = V_P;
    if (out < 0.0f) out = 0.0f;
    f->y1 = out - V_REF;
    return out;
}

// one discrete sample, in MAME's units after the route gain
static inline GGSND_HOT float disc_step(void) {
    // the changes due by this sample
    while (q_head != q_tail && (int32_t)(q_at[q_head & (GGSND_QUEUE - 1)] - (uint32_t)pos) <= 0) {
        const uint8_t cv = q_cv[q_head & (GGSND_QUEUE - 1)];
        if ((int32_t)(q_at[q_head & (GGSND_QUEUE - 1)] - (uint32_t)pos) < 0) ggsnd_stats.late++;
        if (in_now[cv >> 4] != (cv & 15)) still = false;
        in_now[cv >> 4] = cv & 15;
        q_head++;
    }
    pos++;
#ifndef GGSND_NO_STILL
    if (still) {
        ggsnd_still++;
        return still_out;
    }
    // (only the filters' state can change: their coefficients are set once)
    uint32_t was[13];
    for (int i = 0; i < 3; i++) memcpy(&was[i * 4], &bp[i].x1, 4 * sizeof(float));
    memcpy(&was[12], &cap_amp, sizeof cap_amp);
#endif
    // node order: DAC 20, filter 11 (data 2); DAC 30, filter 12 (data 1); DAC 40, filter 13 (data 0)
    const float o1 = bp_step(&bp[0], dac_v[in_now[2]]);
    const float o2 = bp_step(&bp[1], dac_v[in_now[1]]);
    const float o3 = bp_step(&bp[2], dac_v[in_now[0]]);
    // the op-amp mixer, then cAmp's high pass
    float v = ((V_REF - o1) * mix_r_inv[0] + (V_REF - o2) * mix_r_inv[1] + (V_REF - o3) * mix_r_inv[2]) * MIX_RF;
    cap_amp += (v - cap_amp) * exp_c_amp;
    v -= cap_amp;
    v *= DISC_TO_MAME;
#ifndef GGSND_NO_STILL
    uint32_t now[13], d = 0;
    for (int i = 0; i < 3; i++) memcpy(&now[i * 4], &bp[i].x1, 4 * sizeof(float));
    memcpy(&now[12], &cap_amp, sizeof cap_amp);
    for (int i = 0; i < 13; i++) d |= was[i] ^ now[i];
    if (!d) {
        still = true;
        still_out = v;
    }
#endif
    return v;
}

void ggsnd_54xx(int ch, uint8_t v, uint64_t now) {
    if (ggsnd_last_in[ch] == v) return;         // input_write: only a change updates
    ggsnd_last_in[ch] = v;
    const uint64_t at = now == UINT64_MAX ? 0 : now + 1;
    if (q_tail - q_head >= GGSND_QUEUE) {       // full: make the oldest now
        const uint8_t cv = q_cv[q_head & (GGSND_QUEUE - 1)];
        in_now[cv >> 4] = cv & 15;
        q_head++;
        ggsnd_stats.dropped++;
    }
    q_at[q_tail & (GGSND_QUEUE - 1)] = (uint32_t)at;
    q_cv[q_tail & (GGSND_QUEUE - 1)] = (uint8_t)(ch << 4 | v);
    q_tail++;
    ggsnd_stats.events++;
}

void ggsnd_init(const uint8_t *prom) {
    wsg_init(&ggsnd_wsg, WSG_3VOICE, 96000, prom);
    q_head = q_tail = 0;
    memset(&ggsnd_stats, 0, sizeof ggsnd_stats);
    disc_reset();
}

// ---- the cart's samples ------------------------------------------------------------------
static wsg_pcm_t pcm;
static float pcm_gain;
static uint64_t wsg_at;                 // WSG ticks made so far
void ggsnd_pcm_init(uint64_t ticks_num, uint64_t ticks_den, float fs, float gain) {
    wsg_pcm_init(&pcm, ticks_num, ticks_den, fs, 15.0f);
    pcm_gain = gain;
    wsg_at = 0;
}

GGSND_HOT void ggsnd_pcm(int16_t *out, int n) {
    for (int i = 0; i < n; i++) {
        const int t = wsg_pcm_ticks(&pcm);
        int32_t s[2];
        wsg_run(&ggsnd_wsg, t, s);
        wsg_at += (uint64_t)t;
        // the discrete samples that start in this bin (4 WSG ticks each)
        float d = 0.0f;
        int nd = 0;
        while (pos * 4 < wsg_at) {
            d += disc_step();
            nd++;
        }
        float x = 0.5625f * (float)s[0] / (384.0f * (float)t);
        if (nd) x += d / (float)nd;
        out[i] = wsg_pcm_out(&pcm, x, pcm_gain);
    }
}

void ggsnd_mame48(float *out, int n) {
    for (int i = 0; i < n; i++) {
        int32_t s[2];
        wsg_run(&ggsnd_wsg, 4, s);
        wsg_at += 4;
        out[i] = 0.5625f * (float)s[0] / (384.0f * 4.0f) + disc_step();
    }
}
