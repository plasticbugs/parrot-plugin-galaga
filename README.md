# Galaga

Namco's Galaga (1981) on the ColecoVision, from your own MAME set. The board is emulated as MAME 0.288 runs it: its three Z80s, its custom chips and its sound.

## Controls

- Stick, or a pad's d-pad or left stick: move
- Either fire button, or any face button on a pad: fire
- Keypad \* or #, or a pad's minus: coin
- Keypad 1, or a pad's plus: one player
- Keypad 2: two players
- Keypad 3, or a pad's Home button: the settings page (lives, difficulty and the other DIP switches)
- RESET, or both fire buttons and \* held for 2 seconds (Select and Start on a pad): back to the menu

## What it needs

- The plugin goes in `/PLUGINS/ARCADE` on the card.
- Your MAME set "galaga" can go anywhere on the card, as `galaga.zip` or as its loose files. The cart looks for `/ARCADE/galaga.zip` first. If it isn't there, the cart asks you to pick it the first time and remembers where it is. For loose files, pick any one of them. It needs MAME 0.288's set, with `51xx.bin` and `54xx.bin`. Each file is found by its CRC, and the screen says which one is missing. Cart firmware older than 1.11 looks only in `/ARCADE` and `/GALAGA`.
- Settings are kept in `galaga.dip` next to the set. Changing one restarts the game.
- USB pads need a powered hub between them and the cart.

## The screen

The play area is scaled to 3/4. The scores, HIGH SCORE, CREDIT and the ships in reserve are on the left at the arcade's size, and the stage badges are on the right.

## Credits

- MAME 0.288, BSD 3-Clause: the Galaga driver (Nicola Salmoria), the 06XX and 51XX (Mike Harris, Aaron Giles), the 54XX (Aaron Giles), the starfield (Robert Hildinger), the sound circuit (Derrick Renaud, K.Wilkins), the MB88 (Ernesto Corvi), the WSG (Nicola Salmoria, Aaron Giles), the Z80 (Juergen Buchmueller, Andrei I. Holub), the scheduler and screen timing (Aaron Giles), the 74LS259 (AJR), resistor weights (Couriersud): <https://github.com/mamedev/mame>
- Parrot Cart plugin template and SDK, by the Parrot Cart contributors, MIT: <https://github.com/plasticbugs/parrot-plugin-template>
- TinyUSB, by Ha Thach and contributors, MIT: <https://github.com/hathach/tinyusb>
- OGX-Mini's Xbox pad drivers, by wiredOpposite, OpenStickCommunity, Jason Skuby and Ryan Wendland, MIT: <https://github.com/wiredopposite/OGX-Mini>
- Raspberry Pi Pico SDK, BSD 3-Clause: <https://github.com/raspberrypi/pico-sdk>

Galaga is a trademark of its owner. This plugin isn't made or approved by them. It has no part of the game in it, and runs the ROMs you put on the card.

## Building

```sh
cmake -B build -G Ninja -DPICO_SDK_PATH=$HOME/pico-sdk
ninja -C build                     # build/GALAGA.CVP
```

The code is in `src/`:

| File | What |
|---|---|
| `gg.c`, `gg.h` | the board: three Z80s (`lib/z80`), the 06XX, the 51XX and 54XX as MB88s, the latches, the watchdog and the screen's timing, on MAME's scheduler (`lib/sched`) |
| `mb88.h`, `mb88.inc` | the MB88xx MCU, from MAME's `mb88xx.cpp` |
| `ggsnd.c`, `ggsnd.h` | the WSG (`lib/wsg`) and the 54XX's noise through MAME's discrete circuit, as the cart's samples |
| `ggvid.c`, `ggvid.h` | the palette, the tiles, the sprites and the starfield |
| `play.c`, `play.h` | a list at a time: the board, the picture at 3/4 with the status rows in the margins, the samples, and what the console has sent again in turn |
| `ggroms.c` | the set's files by size and CRC-32 |
| `main.c` | the console, the card, the controls and the note |

## Tests

The board matches MAME 0.288 frame for frame. `test/gg/` builds it for the
Mac and writes what the kit's `tools/mame-compare` dumps from MAME, so the
two can be compared: RAM, every CPU's registers, the 51XX and 54XX, the
WSG and 06XX writes with their times, and the picture.

```sh
test/gg/build.sh /tmp/gg_host
/tmp/gg_host galaga.zip /tmp/gg -frames 9000 -bot /tmp/gg/script.txt     # a game played by a bot
MAME_ROMPATH=dir-with-coleco.zip tools/mame-compare/mame-dump.sh test/gg/galaga.desc /tmp/gm \
    -roms galaga.zip -frames 9000 -pixevery 60 -script /tmp/gg/script.txt -wav /tmp/gm/mame.wav
/tmp/gg_host galaga.zip /tmp/gg -frames 9000 -script /tmp/gg/script.txt -s16 /tmp/gg/cart.s16
python3 tools/mame-compare/compare.py test/gg/galaga.desc /tmp/gm/mame.dump /tmp/gg/model.dump \
    /tmp/gm/mame.pix /tmp/gg/model.pix --taps /tmp/gm/mame.taps /tmp/gg/model.taps --strict
python3 tools/samplecmp.py /tmp/gm/mame.wav /tmp/gg/cart.s16 --window 22 10 --max-lag 0.2
```

`test/bench.c` is the bench for `tools/armcount` (its first lines say how
to build and run it).

`test/run.sh` runs the plugin on the Mac and in MAME's ColecoVision. Without
a card it checks the "no card" screen. With `GALAGA_CARD` set to a card
image that holds your set in `/ARCADE` (`tools/mkcard.sh`), `galaga-play`
plays a minute of the game and checks that no list is late. Then
`galaga-heal` (`test/heal.sh`) plays that minute's lists twice in MAME. The
second time, some lists run twice, as they do on the console when the cart
is late, and near the end the VDP gets what a byte read wrong off the bus
can do to it: a green border, a table moved, and wrong names, patterns and
colours. 600 lists later its registers and tables must be the same as the
first time.

With `GALAGA_ZIP` set to your `galaga.zip`, `galaga-dips` opens the
settings page, sets 5 lives, and checks `galaga.dip` on the card and the
ships in reserve in a game. Then it runs the same card again, a card whose
page is never opened (no file made), and a card with the 16-byte file the
menu makes, which the page's change is written into.

`test/gg/dips.sh galaga.zip "f5 d7"` plays a game with those DIP switches
on the board and in MAME (given to MAME through a cfg file,
`test/dipcfg.py`) and compares them frame by frame.

## The picture on the console

Now and then the console reads a byte of a list wrong off the cart's bus.
That can leave a stray block on the screen, and when the byte is part of a
VRAM address it can set a VDP register instead: the border changes colour,
or a table moves and the whole screen turns to garbage. The console can't
be asked what it has, so `play.c` sends it all again in turn, inside each
list's time. One register goes with every list, so all eight are right
again within 8 lists. A few bytes of the name table and the end of the
sprite table go with every list too, and they come round in about 2
seconds. The pattern and colour tables come round in about 3 seconds, or
sooner when the picture is still.

Pictures are 30 a second at most. Each one is drawn a part at a time,
the status rows and then the play area 32 of the game's lines at a time,
for as long as each list has time for it, so the cart keeps up. A busy
screen like the power-on test's grid takes a few lists a picture.

The note on the menu after RESET reads like `GALAGA 30/s 0L 11.2ms p0 s0
h0`. That's pictures a second (30 at most), lists the console ran again
because the cart was late (L, since the start), and the average time a
list took on the cart in the last second. The last three are counts from
the cart's bus loop since the start (`cvf_bus_counts()`): `p` counts
addresses that looked like a select for two samples and weren't, `s`
selects taken as their read ended, and `h` addresses that looked like the
header ($8000) and weren't. In the model they're always 0.

## License

BSD-3-Clause. Source: <https://github.com/plasticbugs/parrot-plugin-galaga>
