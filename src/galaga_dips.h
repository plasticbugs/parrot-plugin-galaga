// galaga_dips.h -- made by tools/mkdips.py from MAME 0.288's galaga (Galaga (Namco rev. B)); don't edit.
// Its ports: 0 DSWA, 1 DSWB.
// Command: tools/mkdips.py galaga --title GALAGA -o src/galaga_dips.h
#pragma once
#include "dips/dips.h"

static const dips_switch_t galaga_dips_sw[] = {
    {"DIFFICULTY", 0, 0x03, 0, 4},   // DSWA Difficulty
    {"DEMO SOUNDS", 0, 0x08, 4, 2},   // DSWA Demo Sounds
    {"BONUS LIFE", 1, 0x38, 6, 16},   // DSWB Bonus Life
    {"LIVES", 1, 0xc0, 22, 4},   // DSWB Lives
    {"COINAGE", 1, 0x07, 26, 8},   // DSWB Coinage
};

static const dips_option_t galaga_dips_opt[] = {
    {0x03, DIPS_ALWAYS, 0, 0, "EASY"},
    {0x00, DIPS_ALWAYS, 0, 0, "MEDIUM"},
    {0x01, DIPS_ALWAYS, 0, 0, "HARD"},
    {0x02, DIPS_ALWAYS, 0, 0, "HARDEST"},
    {0x08, DIPS_ALWAYS, 0, 0, "OFF"},
    {0x00, DIPS_ALWAYS, 0, 0, "ON"},
    {0x20, 1 | DIPS_NE, 0xc0, 0xc0, "20K,60K +60K"},
    {0x18, 1 | DIPS_NE, 0xc0, 0xc0, "20K & 60K ONLY"},
    {0x10, 1 | DIPS_NE, 0xc0, 0xc0, "20K,70K +70K"},
    {0x30, 1 | DIPS_NE, 0xc0, 0xc0, "20K,80K +80K"},
    {0x38, 1 | DIPS_NE, 0xc0, 0xc0, "30K & 80K ONLY"},
    {0x08, 1 | DIPS_NE, 0xc0, 0xc0, "30K,100K +100K"},
    {0x28, 1 | DIPS_NE, 0xc0, 0xc0, "30K,120K +120K"},
    {0x00, 1 | DIPS_NE, 0xc0, 0xc0, "NONE"},
    {0x20, 1, 0xc0, 0xc0, "30K,100K +100K"},
    {0x18, 1, 0xc0, 0xc0, "30K & 150K ONLY"},
    {0x10, 1, 0xc0, 0xc0, "30K,120K +120K"},
    {0x30, 1, 0xc0, 0xc0, "30K,150K +150K"},
    {0x38, 1, 0xc0, 0xc0, "30K ONLY"},
    {0x08, 1, 0xc0, 0xc0, "30K & 100K ONLY"},
    {0x28, 1, 0xc0, 0xc0, "30K & 120K ONLY"},
    {0x00, 1, 0xc0, 0xc0, "NONE"},
    {0x00, DIPS_ALWAYS, 0, 0, "2"},
    {0x80, DIPS_ALWAYS, 0, 0, "3"},
    {0x40, DIPS_ALWAYS, 0, 0, "4"},
    {0xc0, DIPS_ALWAYS, 0, 0, "5"},
    {0x04, DIPS_ALWAYS, 0, 0, "4 COINS/1 CREDIT"},
    {0x02, DIPS_ALWAYS, 0, 0, "3 COINS/1 CREDIT"},
    {0x06, DIPS_ALWAYS, 0, 0, "2 COINS/1 CREDIT"},
    {0x07, DIPS_ALWAYS, 0, 0, "1 COIN/1 CREDIT"},
    {0x01, DIPS_ALWAYS, 0, 0, "2 COINS/3 CREDITS"},
    {0x03, DIPS_ALWAYS, 0, 0, "1 COIN/2 CREDITS"},
    {0x05, DIPS_ALWAYS, 0, 0, "1 COIN/3 CREDITS"},
    {0x00, DIPS_ALWAYS, 0, 0, "FREE PLAY"},
};

static const dips_game_t galaga_dips = {
    "GALAGA", "galaga", 2, 5, 0,
    {0xf7, 0x97},
    {0x0b, 0xff},
    galaga_dips_sw, galaga_dips_opt,
};
