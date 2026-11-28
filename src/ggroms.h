// SPDX-License-Identifier: BSD-3-Clause
// ggroms.h -- the files of MAME 0.288's "galaga" set the board needs, by
// size and CRC-32 (galaga.cpp's ROM_START, namco51.cpp's and namco54.cpp's),
// and where each goes in gg_rom. prom-2.5c (timing) isn't used.
#pragma once
#include "arcade/arcroms.h"

#define GG_NROMS 15
extern const arc_rom_t gg_roms[GG_NROMS];
