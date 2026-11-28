// SPDX-License-Identifier: BSD-3-Clause
#include "ggroms.h"

#include "gg.h"

const arc_rom_t gg_roms[GG_NROMS] = {
    {"gg1_1b.3p", 0x1000, 0xab036c9f, gg_rom.main},
    {"gg1_2b.3m", 0x1000, 0xd9232240, gg_rom.main + 0x1000},
    {"gg1_3.2m", 0x1000, 0x753ce503, gg_rom.main + 0x2000},
    {"gg1_4b.2l", 0x1000, 0x499fcc76, gg_rom.main + 0x3000},
    {"gg1_5b.3f", 0x1000, 0xbb5caae3, gg_rom.sub},
    {"gg1_7b.2c", 0x1000, 0xd016686b, gg_rom.sub2},
    {"gg1_9.4l", 0x1000, 0x58b2f47c, gg_rom.gfx1},
    {"gg1_11.4d", 0x1000, 0xad447c80, gg_rom.gfx2},
    {"gg1_10.4f", 0x1000, 0xdd6f1afc, gg_rom.gfx2 + 0x1000},
    {"prom-5.5n", 0x20, 0x54603c6b, gg_rom.proms},
    {"prom-4.2n", 0x100, 0x59b6edab, gg_rom.proms + 0x20},
    {"prom-3.1c", 0x100, 0x4a04bb6b, gg_rom.proms + 0x120},
    {"prom-1.1d", 0x100, 0x7a2815b4, gg_rom.snd},
    {"51xx.bin", 0x400, 0xc2f57ef8, gg_rom.mcu51},
    {"54xx.bin", 0x400, 0xee7357e0, gg_rom.mcu54},
};
