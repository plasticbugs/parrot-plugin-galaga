// SPDX-License-Identifier: BSD-3-Clause
// play.h -- the game a list at a time: the board run for the list's time,
// its picture on the console's screen (the play area at 3/4, the status
// rows in the margins at the arcade's size) and its sound as the list's
// samples (lib/arcade). main.c reads the controls and the card and sends
// the lists; test/bench.c runs this without the cart for tools/armcount.
//
// The screen, 256 x 192:
//
//   x 0-47     the left margin, 6 characters: 1UP and its score, HIGH
//              SCORE and the high score, 2UP and its score, and at the
//              bottom the ships in reserve or CREDIT
//   x 48-215   the play area: the game's 224 x 256 (its monitor is turned)
//              at 3/4, 168 x 192
//   x 216-255  the right margin, 5 characters: the stage badges, at the
//              bottom
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "arcade/arcrun.h"
#include "arcade/arcscreen.h"

typedef struct {
    bool left, right;                   // the stick (the game's is left and right only)
    bool fire, coin, start1, start2;
} play_in_t;

// the ROMs are in gg_rom: power on, and the console's screen to black
void play_start(void);
// the board at power on again (its switches changed), the screen's copy of
// the console's tables kept, and the screen to black
void play_restart(void);
// the whole picture drawn again over whatever the console shows (the
// settings page's), the board carrying on
void play_redraw(void);
// the sound off: the PSG bytes into psg (10 bytes), their count
int play_silence(uint8_t *psg);
// one list: the controls, the board for the list's time, the picture if
// one is due, the samples; the list into out (CVF_LIST_MAX of room).
// Returns its length.
size_t play_list(uint8_t *out, const play_in_t *in);
// the cart's microseconds, for play_list to time its drawing: main.c's is
// time_us_32(), test/bench.c's bench_us()
uint32_t play_us(void);

// the screen black (play_start does this), and an 8 x 8 glyph on it
// (lines' bit 7 the left pixel) at character col, row, for a message
void play_black(void);
void play_glyph(int col, int row, const uint8_t lines[8], uint8_t colour);

// the picture's scratch, free until play_start: the ROMs' zip goes through it
#define PLAY_SCRATCH 11264
extern uint8_t play_scratch[PLAY_SCRATCH];

// the margins' character at row y (0-23), column x (0-31) as last drawn:
// the game's code | colour << 8, 0x24 a space (for the tests)
uint16_t play_hud_cell(int y, int x);

extern arc_screen_t play_screen;
extern arc_run_t play_run;              // .pictures: pictures made, .lists
extern uint32_t play_coins;             // coins dropped
extern uint32_t play_healed;            // lists with a register and names sent again
extern uint32_t play_parts;             // parts of pictures drawn (the status rows, the chunks)
