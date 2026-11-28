// SPDX-License-Identifier: MIT
// tools/armcount/benchclock.h -- the cart's clocks in a bench. armcount.py
// keeps them from the cycles it counts (docs/testing.md, "Fast enough on
// the cart"): bench_us() reads the microseconds where the pico-sdk's
// time_us_32() does (TIMER0's TIMERAWL, at 150 MHz), and bench_cycles()
// the M33's cycle counter (the DWT's CYCCNT). Built for the computer
// (tools/armcount/host.sh, BENCH_HOST), they're the computer's own time.
//
// A plugin that times its own work, such as a picture drawn a band at a
// time until the list's budget is spent, reads its clock through a
// function of its own: in the plugin, `return time_us_32();`, and in the
// bench, `return bench_us();`. A file the bench builds can't include the
// pico-sdk's headers.
#pragma once
#include <stdint.h>

#ifdef BENCH_HOST
#include <time.h>
static inline uint32_t bench_us(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint32_t)((uint64_t)t.tv_sec * 1000000u + (uint64_t)t.tv_nsec / 1000u);
}
static inline uint32_t bench_cycles(void) { return bench_us() * 150u; }
#else
static inline uint32_t bench_us(void) { return *(volatile uint32_t *)0x400b0028; }      // TIMER0's TIMERAWL
static inline uint32_t bench_cycles(void) { return *(volatile uint32_t *)0xE0001004; }  // the DWT's CYCCNT
#endif
