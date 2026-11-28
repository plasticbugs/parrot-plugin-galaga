# lib/arcade

What an arcade plugin needs around its board: the frame kernel's lists
with samples back to back, the SN76489 as a DAC, a Graphics II picture
sent 8 pixels at a time, the loop that runs the board a list at a time,
the coin switch, and the board's ROMs from the user's card. The cart's
arcade plugins each had their own copy. This is that code, with one API.

The board itself (its CPUs, video and sound chips) stays in the plugin.
`lib/arcade` only takes the board's picture and sound to the console.

| File | What |
|---|---|
| `arclist.h`, `arclist.c` | the kernel's costs, a list built and costed a command at a time, a back-to-back list with samples |
| `arcdac.h`, `arcdac.c` | samples (int16_t) to the SN76489's writes, with a soft knee and a fade-in after silence |
| `arcdac3.h` | the DAC's table, made by `tools/mkdac3.py` from `tools/ladder.json` |
| `arcscreen.h`, `arcscreen.c` | the picture wanted and the console's video RAM, and the lists that bring one to the other |
| `arcrun.h` | how far to run the board for each list, which VBLANK to draw, the lists run again, and the coin |
| `arcroms.h`, `arcroms.c` | the ROMs from the card by size and CRC-32, loose or zipped, through a scratch buffer, or from memory |
| `test.c` | the smoke test (`lib/test.sh`) |

Add the four `.c` files to the plugin's sources, with the SDK's
`swzip.c` for zips (`lib/` is on the include path already). The ROMs
need the card: `cvsd_use`, or the card feature (`docs/features.md`).

```cmake
target_sources(mygame PRIVATE
    ${PARROTCART_DIR}/lib/arcade/arclist.c ${PARROTCART_DIR}/lib/arcade/arcdac.c
    ${PARROTCART_DIR}/lib/arcade/arcscreen.c ${PARROTCART_DIR}/lib/arcade/arcroms.c
    ${PARROTCART_SDK}/sdk/swzip.c)
parrotcart_frames(mygame BACK_TO_BACK)
```

The lists' hot functions go in RAM on the cart (`.time_critical`).

## The loop

```c
#include "arcade/arcdac.h"
#include "arcade/arcroms.h"
#include "arcade/arcrun.h"
#include "arcade/arcscreen.h"

static arc_screen_t screen;
static arc_dac_t dac;
static arc_run_t run;
static arc_coin_t coin;
static arc_late_t late;
static uint8_t list[CVF_LIST_MAX];

// the ROMs: MAME's names, sizes and CRC-32s, and where each one goes
static const arc_rom_t roms[] = {{"tm1", 0x2000, 0x1551f1b9, maincpu}, ...};
uint32_t found = arc_roms_load(&fs, "/TIMEPLT", "/TIMEPLT.ZIP", roms, n, buf, sizeof buf, tick);
if (found != ARC_ROMS_ALL(n)) { arc_roms_missing(roms, n, found, &first); ... say so ... }

arc_screen_init(&screen);
arc_dac_init(&dac);
arc_run_start(&run, board_time(), ARC_CYCLES_Q16(BOARD_HZ), 2600, 4);
arc_late_start(&late, cvf_frames(), cvf_waiting());
for (;;) {
    coin_switch = arc_coin(&coin, coin_key_down);       // once a list
    board_run_to(arc_run_next(&run));                    // the board's VBLANKs call arc_run_vblank
    int k = arc_run_picture(&run, screen.dirty);
    if (k >= 0) draw(&screen, &kept[k]);                 // arc_screen_span + arc_screen_band
    const arc_pcm_t *p = arc_dac_samples(&dac, samples, ARC_PCM_N);
    size_t len = arc_screen_pcm_list(&screen, list, p);
    while (!cvf_publish(list, len)) cvf_task(time_us_32());
    arc_late_published(&late);
    // once a second, the note (32 characters at most): pictures a second,
    // and arc_late(&late, cvf_frames(), cvf_waiting()), the lists the
    // console ran again because the next wasn't there in time
}
```

`test/arcade` is this loop with a made-up board, and `test/run.sh
arcade` runs it on the console's model and in MAME. `arcade-late` makes
it late now and then, and checks the note's count against the model's.

## RAM

The ROMs as they are on the chips are often more than the board needs
and more than the cart can keep beside everything else. Read them into a
scratch buffer the game uses only later (the picture's), decode them
into the board's own arrays, and give the buffer back:

```c
size_t used = arc_roms_place(group, n, scratch);       // each one's `to`, one after another
uint32_t found = arc_roms_load(&fs, "/GAME", "/GAME.ZIP", group, n,
                               scratch + used, room - used, tick);   // the zip's pieces after them
decode(scratch);                                        // decrypt, interleave, nibbles together
```

A set too big for the buffer goes in groups, each decoded before the
next is read over it. Popeye reads 70 KB that way through its 57 KB
picture buffer: the program, text and PROMs, then the sprites. A ROM the
board reads as it is can stay where it was loaded, with a pointer to it,
if nothing else uses that place.

A bench for `tools/armcount` has no card: it gets the user's zip with
`--load bench_data=game.zip` into a fixed array. `arc_zip_size()` finds
where the zip ends in it, and `arc_roms_take_mem()` reads the ROMs from
it as `arc_roms_load()` does from the card (`docs/testing.md`, "Fast
enough on the cart").

## The numbers

A list with samples holds `ARC_PCM_N` (100) of them, and its commands
come to `ARC_PCM_LIST_T` (59,900 cycles) by `gbkernel.asm`'s header. The
console then plays 100 samples every `ARC_PCM_PERIOD_T` (60,359), about
5,930 a second (`ARC_PCM_RATE_Q8`). MAME 0.288 runs each sound byte a
cycle faster than the header counts, so the list is long enough there
too for up to `ARC_PCM_BYTES_MAX` (520) sound bytes; a list has about
450. The plugin's own count of a list must not start late: Time Pilot
counted from cycle 357, came to 60,036, and MAME waited after most of its
lists (`references/porting.md`, "Lists back to back").

A picture that changes more than a list can carry goes over several
lists, and `arcrun.h` makes the next picture only once the console has
the last one, or every `skip` lists (4 above). The game runs at its own
speed meanwhile. A whole new screen (12,288 bytes) takes 7 plain lists,
or 21 lists with samples (`lib/test.sh`'s figures).

## Where it came from

The cart's Donkey Kong, Time Pilot and Mappy plugins share this code,
and Pac-Man's and Q*bert's lists and DAC came before them. `arcrun.h`
is Time Pilot's `tprun.c` and Mappy's `mprun.c`. `arcroms.c` reads zips
by PKWARE's APPNOTE, with the SDK's `swzip_inflate`. All of it is the
Parrot Cart contributors' own, under the kit's MIT license.

## How it was checked

`test.c` (`lib/test.sh`) checks:

- each list's cost against the kernel's rules, as `test/host/host.c`
  counts them, and that a list with samples is over a frame by MAME's
  count;
- that sample k starts within 9 cycles of where it should;
- the picture, through a model of the console's video RAM: plain lists,
  lists with samples, the change from one to the other, any colours;
- the DAC's bytes;
- the ROMs from stored and deflated zips, loose files, a wrong CRC-32, a
  file twice, and one too big;
- the loop's VBLANK slots and the coin switch.

`test/run.sh arcade` runs `test/arcade` on the console's model and in
MAME: 162 lists back to back in 3 seconds, none waited for, the same
picture in both, a coin, and the message when a ROM is missing.

The lists and the DAC are Time Pilot's and Mappy's, with the list's
length set as above. The table in `arcdac3.h` is the same as theirs,
byte for byte.
