// SPDX-License-Identifier: BSD-3-Clause
// ggsnd.h -- Galaga's sound: the 3-voice WSG (lib/wsg) and the 54XX's
// three noise channels through MAME 0.288's discrete circuit
// (galaga_a.cpp's galaga_discrete: a 4-bit resistor DAC, an op-amp band
// pass and an op-amp mixer for each), made into the cart's samples.
//
// The discrete nodes are ports of MAME's disc_mth.hxx and disc_flt.hxx
// (DST_DAC_R1, DST_OP_AMP_FILT's DISC_OP_AMP_FILTER_IS_BAND_PASS_1M,
// DST_MIXER's DISC_MIXER_IS_OP_AMP with cAmp), by K.Wilkins and Derrick
// Renaud, BSD-3-Clause; see THIRD-PARTY.md.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "wsg/wsg.h"

#define GGSND_DISC_HZ 48000u            // the discrete circuit's rate: MAME's sample rate

extern wsg_t ggsnd_wsg;

// power on: the WSG with its PROM; the discrete circuit at rest
void ggsnd_init(const uint8_t *prom);
// the 54XX's outputs: channel 0-2 (MAME's NAMCO_54XX_0..2_DATA), its 4-bit
// value, and MAME's sample index for it (floor(time x 48 kHz), or
// UINT64_MAX at time zero). A change sounds from the next sample.
void ggsnd_54xx(int ch, uint8_t v, uint64_t now);
// true if ggsnd_54xx(ch, v, ...) would do nothing (v is the input already)
extern uint8_t ggsnd_last_in[3];
static inline bool ggsnd_54xx_same(int ch, uint8_t v) { return ggsnd_last_in[ch] == v; }

// the lists' samples: rate_num / rate_den WSG ticks a sample (the bins),
// fs the samples' rate, gain the DAC levels for MAME's 1.0, times 64
void ggsnd_pcm_init(uint64_t ticks_num, uint64_t ticks_den, float fs, float gain);
// the next n samples (the board must have run past them)
void ggsnd_pcm(int16_t *out, int n);
// MAME's mix for the Mac's tests: the next n samples at 48 kHz, as
// MAME's speaker sums them (WSG and discrete, route gains applied), in
// MAME's units (1.0 full scale)
void ggsnd_mame48(float *out, int n);

typedef struct {
    uint32_t events, dropped;           // 54XX changes queued, and made early (queue full)
    uint32_t late;                      // made after their sample (should stay 0)
} ggsnd_stats_t;
extern ggsnd_stats_t ggsnd_stats;
