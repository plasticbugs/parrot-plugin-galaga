# Porting an emulator or other big code

The published plugins are worked examples, each with its full source:

| Plugin | Repository | Core | What to look at |
|---|---|---|---|
| NES | `parrot-plugin-nes` | QuickNES (LGPL-2.1) | `src/nescv.c`, the picture encoder the others reuse (now in the kit as `lib/nescv`), and `nesapu.h` for sound |
| Game Boy | `parrot-plugin-gameboy` | Peanut-GB (MIT) | saves written in `cvf_on_exit()`, a speed-up that skips the game's wait loops |
| Master System, Game Gear | `parrot-plugin-sms-gamegear` | SMS Plus (GPL) | another machine on `nescv` |
| PC Engine | `parrot-plugin-pcengine` | PCE-GO (GPL-2.0) | a picture bigger than the TV: view keys and squeezing |
| Vectrex | `parrot-plugin-vectrex` | its own, following MAME's Vectrex driver (BSD-3-Clause) | vectors drawn into a bitmap |
| Star Wars, The Empire Strikes Back | `parrot-plugin-starwars`, `parrot-plugin-esb` | their own boards, following MAME's Atari Star Wars driver (BSD-3-Clause) | an arcade vector game drawn into a bitmap, the TMS5220's speech through the DAC, a flight yoke on the stick |
| Donkey Kong, Time Pilot, Mr. Do! and the other arcade games | `parrot-plugin-dkong`, `parrot-plugin-timeplt`, `parrot-plugin-mrdo`, ... | their own boards, following MAME's drivers (BSD-3-Clause) | a portrait screen at 3/4 with the HUD in the margins, the sound CPU, tests against MAME (Time Pilot's and Mr. Do!'s `test/`) |
| SCUMM | `parrot-plugin-scumm` | ScummVM's SCUMM engine (GPL) | a 900 KB plugin run from flash (`XIP`), a mouse pointer as a sprite, MIDI out to a computer |

They are at `https://github.com/plasticbugs/<repository>`. The kit
itself (its examples, `lib/`, `test/` and these references) is enough to
port something. When you can reach GitHub, the plugin closest to the job
is still worth reading before you design a port, for the choices it
made.

## Plan around the budgets

| Budget | Size |
|---|---|
| CPU | one Cortex-M33 at 150 MHz for the plugin (core 1 serves the bus) |
| a TV frame | 16.7 ms |
| video RAM writes | about 1,800 bytes a frame, in the frame kernel |
| SRAM | about 507 KB for code, data and heap |
| PSRAM | 8 MB, slower than SRAM and read through a cache |

- **Keep the game's speed and the picture's rate apart.** Run the core at
  its own speed, 60 frames of game time a second, and send the TV a new
  picture only when the last one has fully arrived. A busy picture then
  takes a few frames, the game doesn't slow down, and the console always
  shows a whole picture. The NES and PC Engine plugins work this way,
  and the PC Engine plugin's note shows the pictures a second it got.
- **Don't change the system clock.** The SDK's bus loop on core 1 is
  timed for 150 MHz. A 200 MHz build of the PC Engine plugin crashed the
  console.
- **Big data goes in PSRAM**: the game's ROM, buffers, tables. Hot loops
  and the data they touch every cycle stay in SRAM. A cache miss to PSRAM
  costs far more than an SRAM read.
- **Measure on the cart.** The simulator runs the loop far faster than the
  M33 does. Put the slowest frame time, pictures a second and frames
  missed into the note (`cvf_note`), so the user can read them after
  RESET and tell you.

## Timing

`parrotcart_frames()` builds the plugin with the frame kernel and the
SDK's two-sample bus loop (`cvframes_serve2()`, `cvfserve.S`). Core 1
acts on an address only when two samples of the console's pins, 60 ns
apart, agree. The older loop acted on one sample. On a console, the
74HCT245 switching the data bus spoils a sample now and then, and with
the old loop The Empire Strikes Back got wrong bytes: commands out of
place, a green border, a restart. With the new loop it played clean, and
all the cart's frame plugins are built with it now. Don't switch it off,
and leave the clock at 150 MHz, which it is timed for.

- **The budget.** A frame is 59,736 Z80 cycles, and the vertical blank
  is the first 15,960 of them. Add up each list's cost as you build it,
  by the costs in `gbkernel.asm`'s header: 480 for the kernel's start
  (660 with `CONTROLLER2`), a video RAM run 106 plus 23 a byte in the
  blank and 31 a byte after it, sound 75 plus 52 a byte (the chip holds
  the Z80 for about 29 cycles at each byte), a register 114, and 54 and
  52 for the two ends. The models in `test/run.sh` and the simulator
  fail a list whose blank part runs past 15,360 cycles or whose whole
  runs past 58,536. The template keeps 2,000 and 4,000 cycles in hand.
  That leaves room for about 1,800 bytes of video RAM a frame.
- **Safe to run twice.** When no new list has come, the console runs the
  last one again. Absolute video RAM writes, registers and sound bytes do
  no harm twice. Writing the noise's kind and rate restarts the noise, so
  write that register only when it changes.
- **Publishing.** `cvf_publish()` copies the list and returns false while
  the one before is still waiting. If you keep a copy of the console's
  video RAM, never drop a list. Keep it and offer it again until it's
  taken, or your copy and the console part ways. Make the next list as
  soon as the last is taken. A list that isn't there in time means the
  console runs the last one again, and its sound repeats.
- **Telling you're behind.** The SDK has no signal for it, but
  `cvf_frames()` counts every list the console starts, a repeated one
  too. Count the lists you publish. When `cvf_frames()` has gone up by
  more than that since the start, the difference is the lists the
  console ran again, less one if a list is still waiting
  (`cvf_waiting()`). `lib/arcade/arcrun.h`'s `arc_late()` keeps the
  count, and `test/run.sh`'s `arcade-late` checks it against the model's.
  The arcade plugins put it in their note.
- **The note.** The cart's arcade plugins leave one like
  `60/s 0L 8.7ms s0 h1`: pictures a second, lists the console ran again
  since the start, the slowest list lately, and from `cvf_bus_counts()`
  the addresses the bus loop refused (`s` looked like a select, `h` like
  the header). A few refusals are normal. They are addresses the old loop
  would have acted on. The menu shows the first 32 characters of a note
  and drops the rest, so put what matters first and keep the plugin's
  name short (`POPEYE 60/s 0 late 9.1ms` is 24).

### Lists back to back

A plugin that plays samples (below, "The sound") makes every list a
little longer than a frame. The console then goes from one list straight
into the next without waiting for the frame's start, and a list's length
is the sample clock. Build it with `parrotcart_frames(mygame
BACK_TO_BACK)`. That changes nothing on the cart, but the models then
check each list past 58,536 cycles as a back-to-back one:

- By MAME's costs (below), the list plus the kernel's 459 cycles between
  lists must come to more than a frame, 59,736. A shorter one makes the
  console wait for the next frame, a gap in the sound, and the models
  fail it. So does the MAME step in `test/run.sh`, which counts the
  lists followed by a wait.
- Only the first list starts in the vertical blank. The others start
  wherever the last one ended, so their blank part must be empty and
  every video write goes in the second part, at 31 cycles a byte.
- `cvf_frames()` counts the lists the console starts, not TV frames.

Without `BACK_TO_BACK`, the models fail every list past 58,536 cycles.
If such a list has nothing in its blank part, they also say it may be
meant to run back to back.

[`examples/samples`](https://github.com/plasticbugs/parrot-plugin-template/tree/main/examples/samples) does all of it: 100 samples a list, evenly spaced,
with runs of the picture between them to fill the time. `lib/arcade`
builds such lists for an arcade plugin, with the picture and the DAC
(its README).

How long to make a list: count its commands by the header's costs, from
its first command. MAME 0.288 runs a sound byte a cycle faster than the
header counts, and the kernel takes 459 cycles between back-to-back
lists. So a back-to-back list's period in MAME is

```
commands by the header's costs - sound bytes + 459
```

That's measured, to the cycle, in MAME with the frame kernel, for lists
of 100 to 500 sound bytes. On the console a sound byte costs what the
header says (it counts the chip's wait), so there the period is about
the commands plus 459. Keep the count the same in every list, so the
console's sample clock is steady, and make it long enough for the most
sound bytes a list can have:

```
commands >= 59,277 + the most sound bytes in a list + about 100 to spare
```

With `CONTROLLER2` the kernel takes 638 cycles between lists, so it's
59,098 there.

[`examples/samples`](https://github.com/plasticbugs/parrot-plugin-template/tree/main/examples/samples) has 307 sound bytes and about 59,690 cycles of
commands, 86 to 99 over a frame in MAME. An arcade plugin's 100 samples of three writes
each, up to two more each for the timing and eight for the tones come to
508 bytes. That needs about 59,890 cycles of commands. Time Pilot and
Mappy count a list from 357, so for them it's about 60,250 (Mappy has
60,236). Time Pilot's 60,036 is 200 short: in a 30-second run, MAME
waits after 1,726 of its 1,775 lists. The console plays 100 samples in
`commands + 459` cycles, about 5,930 a second.

The costs, by each count:

| | `gbkernel.asm`'s header | MAME 0.288 |
|---|---|---|
| a video RAM run of n bytes, after the blank | 106 + 31n | the same |
| sound, n bytes | 75 + 52n | 75 + 51n |
| from a list's end to the next one's first command, back to back | | 354 (533 with `CONTROLLER2`) |
| the NMI, once a frame, wherever the list is | | 105 |
| from the last sample's first write to the next list's first | | 688 |

A list of 100 samples has about 310 sound bytes, so by MAME's costs it's
about 0.5% shorter than the header says, and its samples play that much
faster in MAME. That's fine for the sound, but don't expect the header's
costs to give an exact sample clock.

## The picture

The TMS9918 has 15 fixed colours, two per 8x1 run, and 256x192 pixels.
Most machines have more colours, finer colour placement and a taller
picture.

- **Colours**: map the machine's palette to the nearest of the 15 (the
  encoders use a table), then pick two colours per 8x1 run. Dark colours
  mostly vanish, because the palette has almost none. Most arcade boards
  make each colour from a few bits through resistors. Don't work the
  levels out by hand: `lib/resnet` has MAME's
  `compute_resistor_weights()` and `combine_weights()`, with the same
  names and arguments, so the driver's palette function ports line for
  line. Work the weights out once at the start and keep each channel's
  levels as a table of ints, since doubles are slow on the M33. A board
  that uses MAME's `res_net_info` form (`compute_res_net`, as Popeye
  does) still needs its own code.
- **Tiles**: if the machine draws from 8x8 tiles, as the NES, SMS and PC
  Engine do, cut the picture along its tile grid. Most cells repeat, so
  each third of the screen keeps a cache of 256 cell patterns and a
  picture costs 16 bytes for each new cell plus the names that change.
  The kit's `lib/nescv` does this with double-buffered name tables, so a
  picture is never shown half drawn. Feed it a band of 8 lines at a time
  as the emulator draws, or only the columns that changed
  (`nescv_band_cols()`), and build it with `NESCV_FAST_KEYS`. It's LGPL
  2.1, so a plugin that uses it credits it and links to its source.
- **Height**: games draw 224 to 288 lines and the TV shows 192. Scaling
  the whole picture by 3/4 often fits it with nothing cut off, and the
  SDK does it: `cvscale34()` in `cvscale.h`, built into every frame
  plugin. Of each 4 lines it keeps the 1st and the 4th and turns the
  middle two into one. Where one of those two differs from the lines on
  both sides of it, it keeps that one, so a stroke 1 pixel wide survives.
  Then it does the same with the columns. It works on pens (the machine's
  colour numbers, any 8-bit values), so scale first and map to the
  TMS9918's colours after. A 224x256 picture becomes 168x192, and a
  240x256 one 180x192, with black at the sides.
  For other sizes (278 columns to 256, 215 lines to 179), the kit's
  `lib/scalen` does the same with the pairs spread evenly, and can make
  one 8-line band at a time to save RAM.

  ```c
  // w x h pens (multiples of 4) to 3w/4 x 3h/4; columns cx0 to cx1 - 1 only (0, w: all)
  cvscale34(src, src_stride, w, h, 0, w, dst, dst_stride);
  ```

  A scaled picture no longer lines up with 8x8 tiles, so send it as a
  bitmap: keep a copy of the console's pattern and colour tables and send
  the bytes that change. A view the user moves with keypad keys is the
  other way, for games where fine detail matters more than seeing the
  whole screen, such as ones full of text. Pick a sensible start for it.
- **The arcade layout**: a portrait arcade screen 224 wide comes out 168
  wide at 3/4. Put it in the middle, at x 44, and five 8-pixel columns on
  each side are free, since none of them shares an 8x1 run with the game.
  The cart's Donkey Kong and Pac-Man plugins cut the score, high score,
  lives, level and bonus out of the status rows and set them in those
  margins, with the play area in the middle. If the play area is still
  too tall, scale only it, and move the rest to the margins the same way.
  Text in the margins reads better at the arcade's own size: five columns
  hold five of its 8x8 characters, so draw labels, scores and lives
  unscaled, stacked where they don't fit across, and scale only what has
  to shrink. Scaled 8x8 text loses strokes: Time Pilot's CREDIT came out
  CREDII at 3/4, its T's crossbar gone, until its HUD went to the
  arcade's size. Check every piece of the margins against the arcade's
  picture, glyph by glyph, for a lost stroke or a closed gap.
- **Sprites**: the TMS9918's 32 sprites, 4 to a line, are useful for a
  mouse pointer or a few objects, not for another machine's 64.
- **Model video RAM.** Keep a copy of what the console holds, send only
  the bytes that differ, and keep each list until `cvf_publish()` takes it
  so the model stays in step.

## The sound

The SN76489 has three square-wave voices and a noise voice. Read the
machine's sound registers once a TV frame and turn them into PSG bytes:
the three most important tones, and noise for drums. Samples and voices
don't carry over. `nesapu.h` and the SMS plugin are examples. Send the
bytes in the frame list (command 2), and expect a sound write to cost the
Z80 about 29 cycles more than the chip's datasheet says.

Write the whole chip in every list: each voice's tone and volume and the
noise volume, including what hasn't changed and the volumes of voices
you don't use. Now and then the console reads a byte from the cart
wrong, and if that byte was a sound write, the register stays wrong
until something writes it again. An arcade plugin that set its tones up
once, and never wrote the voices it didn't use, got a low buzz under the
game after one bad byte. It lasted until RESET. Ten bytes cost about 1%
of a frame. If you play samples through the volume registers, set the
tones' pitch again in every list as well. Leave the noise's kind and
rate until they change, because writing that register restarts the
noise.

Samples can go out through tones parked at a period of 1, with their
volumes summed as a DAC. Use three tones: with two, Donkey Kong's sound
had only about 20 distinct levels and was scratchy in quiet parts, and a
third tone fixed it. `tools/mkdac3.py tools/ladder.json OUT.h PREFIX`
makes the table: 512 levels, each a choice of the three attenuations,
from levels measured on a real console, chosen so neighbouring levels
differ little (the console hears a sample's three writes one at a time).
The cart's Q*bert, Pac-Man, Donkey Kong and Time Pilot plugins play their
sound that way, about 6,000 samples a second, with their lists back to
back (above, "Lists back to back"). [`examples/samples`](https://github.com/plasticbugs/parrot-plugin-template/tree/main/examples/samples) is the small
version to start from, and `lib/arcade/arcdac.h` is theirs, with the soft
knee and the fade-in after silence. It's more work than tones, so try
tones first.

### How loud

The cart's first arcade plugins came out far too quiet next to a
cartridge, so the TV had to be turned well up for them. Aim for the
loudness of an ordinary ColecoVision cartridge at the same TV setting.

Four cartridges recorded in MAME with `-wavwrite` and measured with
`tools/wavlevel.py` give an `rms` of -20.5 to -23.9 dBFS (Donkey Kong
-20.5, Smurf -21.1, Lady Bug -23.9, Mr. Do! -23.9), about -22 on
average. Aim within 3 or 4 dB of that and not above it. The first
arcade plugins measured about 12 dB below it.

- With tones, map the machine's full volume to the chip's full volume
  (attenuation 0), not to the middle of its range, and keep the balance
  between the voices.
- With samples, scale the mix up to that level, and round the peaks off
  with a soft knee instead of clipping them. Below the knee k (about 3/4
  of full scale) a sample stays as it is. Above it, with x and y as
  fractions of full scale and the sign kept:
  `y = k + (1 - k) * (1 - exp(-(x - k) / (1 - k)))`. Put it in a table.
- Measure it. `tools/loudness.sh src 30 "SCRIPT"` runs the plugin for
  30 seconds with a script that makes it play, records what it sent
  through the real kernel in headless MAME, and says OK or FAIL against
  the cartridges. It works for screen plugins too: their sound goes to
  `sound.bin` beside `lists.bin`. To compare with a cartridge you own,
  record it in MAME with `-wavwrite` and measure both with
  `python3 tools/wavlevel.py` (`docs/testing.md`, "How loud"). Then ask
  the user to listen on a TV.
- The MAME step needs the ColecoVision BIOS, `coleco.zip`, which the kit
  can't include. Ask the user for the folder that has it and set
  `MAME_ROMPATH` to it. Never copy it into the repository. Without it,
  `loudness.sh` works the level out from the run instead
  (`tools/listlevel.py`), in the same dBFS, within about half a dB of
  MAME.
- To compare with the arcade, `tools/wavlevel.py --span arcade.wav
  plugin.wav` measures over the arcade's seconds with sound, and
  `tools/knee.py` says what the knee takes off each part of the mix.

## Arcade games

Every arcade plugin uses the same keys, so someone who knows one knows
them all:

| | ColecoVision controller | USB pad |
|---|---|---|
| move | the stick | the d-pad or the left stick |
| fire (or jump) | either fire button | any face button |
| twin-stick fire (Robotron) | controller 2's stick | the right stick, or the face buttons (two at once for a diagonal) |
| coin | keypad * or # | - (minus; Share on a PS4 pad) |
| one-player start | keypad 1 | + (plus; Options on a PS4 pad) |
| two-player start | keypad 2 | |
| back to the menu | RESET, or both fire buttons and * held 2 s (the SDK does it) | Select and Start held 2 s (the SDK does it) |

If the game also starts on a fire button, keep that. A one-player game
leaves keypad 2 unused. A game with two fire buttons can give each one
its own: the left fire and `GP_SOUTH`, the right fire and `GP_EAST`. Make
a coin a pulse of about 6 frames from the press, however long the key is
held, and need the key up for 3 frames before the next one. Some games
ignore a coin switch held shut for long, and a key that bounces should
still give one coin. `lib/arcade/arcrun.h`'s `arc_coin()` does this.

`lib/arcade` (its README) is what the cart's Donkey Kong, Time Pilot and
Mappy plugins share around their boards: the lists with samples, the
DAC, the picture 8 pixels at a time, the loop that runs the board a list
at a time, the coin and the ROMs. Start from it.

Read the pad yourself, as below, and not through `cvin_update()`. That
one presses * and # with the pad's top and left buttons, which in an
arcade game would be coins.

A game with a dial or spinner (Star Trek, Tempest) takes it from
`lib/dial/dial.h`: `dial_update(&dial, left, right)` once a list gives
the dial's move from the stick held left or right (faster the longer
it's held), a pad's left stick in proportion, and a mouse's x.

A twin-stick game moves with controller 1's stick and fires the way
controller 2's stick points, in 8 directions. Build it with
`parrotcart_frames(mygame CONTROLLER2)` so the kernel reads controller 2.
On a USB pad, the left stick moves and the right stick fires. A pad
whose right stick doesn't read (a DualShock 4, `docs/features.md`) fires
with the face buttons: top up, bottom down, left left, right right, and
two at once for a diagonal. Keypad 1 and 2, * and # do what they do in
every arcade game, on controller 1.

```c
// once a list, for player 1: the console's controller and USB pad 1
uint8_t joy, fire, lines;
cvf_input(&joy, &fire, &lines);                     // low = pressed
const int key = cvin_decode_key(lines);             // cvinput.h: 0-9, CVIN_STAR, CVIN_HASH, -1
uint32_t dirs = 0, buttons = 0;
gamepad_t p;
if (cvusb_pad(0, &p)) { dirs = cvusb_pad_dirs(&p); buttons = p.buttons; }
const bool up = !(joy & 1) || (dirs & GP_UP);      // right 2, down 4, left 8, the same way
const bool shoot = (fire & 3) != 3 || (buttons & (GP_SOUTH | GP_EAST | GP_WEST | GP_NORTH));
const bool coin = key == CVIN_STAR || key == CVIN_HASH || (buttons & GP_MINUS);
const bool start1 = key == 1 || (buttons & GP_PLUS);
const bool start2 = key == 2;
static int coin_left, coin_wait;                    // one coin a press
if (coin && !coin_wait) coin_left = 6;
if (coin) coin_wait = 3; else if (coin_wait) coin_wait--;
const bool coin_switch = coin_left > 0;             // the game's coin input for this list
if (coin_left) coin_left--;
```

For a twin-stick game, the fire direction from controller 2 and the pad:

```c
// once a list, after the code above; needs parrotcart_frames(mygame CONTROLLER2)
uint8_t joy2, fire2, lines2;
cvf_input2(&joy2, &fire2, &lines2);                 // controller 2, low = pressed
int16_t rx = 0, ry = 0;
if (cvusb_pad(0, &p)) { rx = p.rx; ry = p.ry; }     // the right stick, y up
const bool fire_up    = !(joy2 & 1) || ry > 820 || (buttons & GP_NORTH);
const bool fire_right = !(joy2 & 2) || rx > 820 || (buttons & GP_EAST);
const bool fire_down  = !(joy2 & 4) || ry < -820 || (buttons & GP_SOUTH);
const bool fire_left  = !(joy2 & 8) || rx < -820 || (buttons & GP_WEST);
// (up and down together, or left and right, cancel: no fire that way)
```

[`examples/two-controllers`](https://github.com/plasticbugs/parrot-plugin-template/tree/main/examples/two-controllers) shows both controllers and the pad's two
sticks live, with this rule.

Arcade controls the console doesn't have go on what it does have, and
the README says how:

- **A spinner or dial** goes on the stick: hold left or right to turn,
  faster the longer it's held, up to about the arcade's top speed. On a
  USB pad, the left stick's x turns in proportion.
- **A yoke or analog stick** follows the stick: it moves toward the end
  the stick points to and springs back to the middle when it's let go,
  as in Star Wars. On a USB pad, the left stick sets it directly.
- **More buttons than two**: the two most used get the fire buttons
  (`GP_SOUTH` and `GP_EAST` on a pad), the next go on the stick's up and
  down if the game doesn't use them, and the rest on keypad keys other
  than 1, 2, * and # (and on `GP_WEST`, `GP_NORTH`, `GP_L` and `GP_R`).

The pads need nothing more from the plugin. The SDK finds a pad that's
already on a powered hub when the plugin starts, and one plugged in or
pulled out while it runs (it reads the ports of hubs that never report a
change). On a console that's been tried with the Switch Pro Controller, a
PS4 controller, 8BitDo pads in their Switch mode, and an Anker hub with a
Genesys GL3523 chip. A game whose stick has four ways, not eight, should
turn a diagonal into one of them the way MAME does: the way that came on
last wins.

### The ROM set

On the card, the plugin goes in `/PLUGINS/ARCADE` with the cart's other
arcade games (one row on Home), and its README says so. The README and
`CART-README.md` also say "Galaga is a trademark of its owner. This
plugin isn't made or approved by them.", with no company named as the
owner (`docs/readme-spec.md`).
The user's own MAME set goes in the plugin's `HOME` folder on the card,
as the zip MAME uses (`/DKONG/dkong.zip`) or as its loose files. The SDK
reads the zip: `swzip.h` lists its entries and inflates them (add
`${PARROTCART_SDK}/sdk/swzip.c` to the sources). Find each file by its
CRC from MAME's driver, not by its name, since sets name them
differently, and say on the screen which one is missing or wrong.
`lib/arcade/arcroms.h` does that: list the ROMs by MAME's name, size and
CRC, and `arc_roms_load()` finds them, loose or zipped, and says which
are missing. Decode the PROMs (palette, colour lookup) when the plugin
starts. Never commit a ROM; tests read the user's set from a folder they
name.

### High scores and settings

A board with battery-backed RAM (CMOS, NVRAM) keeps its high scores and
settings there. Keep it on the card in the plugin's `HOME`, in the same
format as MAME's `nvram/<set>/` file, so a user can copy theirs across
either way. Robotron keeps MAME's `nvram` file as `/ROBOTRON/NVRAM`.

- Make the file once, at its full size, at the start (`fs_create()`),
  so later writes go to sectors that are already there.
- Check what you read. A file that's all zeros, or not in the board's
  format, means a fresh start, as MAME does with no file.
- Write it during play, a sector a list, and only when it has changed
  and the game is between waves or at its high-score table. A sector
  write holds the loop up for a few milliseconds, and one a list doesn't
  make a list late. Writing a whole file at once would.

### The arcade picture

- **Palettes that change down the screen.** Some boards change pens as
  the beam draws (Robotron changes its 16 pens line by line). Take the
  board's picture a line at a time as the beam reaches it, with that
  line's palette, and note which 8-pixel words and pens changed so
  the encoder only redoes those.
- **Not 60 pictures a second.** Star Trek draws 40 pictures a second.
  Run the game at its own rate and, at each of its frames, make its
  picture the next one only if the console has had all of the last one.
  Otherwise skip that frame's picture and let the game run on. It shows
  about 36 a second that way, and the sound, which is in every list,
  never waits for the picture. `lib/arcade/arcrun.h` does this.
- **Vector games.** Draw each vector as a line one pixel wide into a
  bitmap the size of the TV. On two colours per 8 pixels, the colour
  drawn last wins. Give way where it matters, as Star Trek's stars' grey
  gives way to any other colour. Check the nearest-colour map by eye:
  the nearest TMS9918 colour in OKLab can be the wrong hue (Star Trek's
  dim olive came out dark red, so it's dark yellow). Small symbols that
  become specks at the TV's size can be drawn bigger about their own
  centre, in the same place. To do that only on the right screen, find
  a vector that only that screen draws (Star Trek's scanner edge).
- **Pictures bigger than the screen.** Some boards draw 512 x 448
  (Popeye), and many landscape games 256 x 224. First check whether 512
  x 448 is really 256 x 224 drawn at twice the size: every layer's
  pixels, places and scroll steps on even coordinates. If so, draw each
  layer at half size directly. It's exact, and the picture takes 57 KB
  instead of 229 KB. Halve a layer with detail of its own a line at a
  time with `scalen_half_line()`, and make the sprites half size once
  at the start with `scfit_sprite_half2()` (a 2 x 2 block is drawn if
  two or more of its four pixels are, in their most common pen). For 224
  lines on 192, keep the score line at full size and scale the rest
  (`scfit_squeeze_init(&q, 224, 192, 8, 0)`). Note which source lines
  changed and remake only the bands `scfit_squeeze_bands()` returns:
  Popeye's average list took 10 ms that way, against 22 ms making the
  whole picture. A full-width score line puts its ends in the screen's
  outer columns, next to the console's border, where an old TV's
  overscan can reach. Nothing in the kit measures how much a TV hides,
  so keep the score line's groups whole and close the gaps with
  `scfit_hud_map()`, as Popeye does (14 pixels in, gaps of 4), and check
  the edges on a real TV. `lib/scalen/README.md`, "Pictures bigger than
  the screen", has the details.
- **A band at a time.** A plugin that makes its picture a band at a time
  doesn't need the board's whole picture. Each band of the squeezed
  picture reads source lines `q.band_lo[b]` to `q.band_hi[b]`, and
  `scfit_squeeze_window()` lines at most (11 for 224 lines to 192 with
  16 kept at the top and 8 at the bottom). Keep those in a window, move
  it on with `scfit_window_to_band()`, which says which line to make
  next, and draw with `scfit_squeeze_row_win()`. Each source line is made
  once a picture, and the output is `scfit_squeeze_row()`'s.

### MAME's source

Port from MAME's source at the version of the MAME you test against
(0.288 here: `mame -version`). A driver's files change between versions,
and a model built from newer code won't match an older MAME. Read the
whole driver, not just its main file: Popeye's video is in
`popeye_v.cpp` and its sound network in `nl_popeye.cpp`, beside
`popeye.cpp` and `popeye.h`, and a port that missed `popeye_v.cpp` had
to work the video out again.

`tools/mame-src.sh` keeps a copy of the parts you need, as a sparse
checkout of github.com/mamedev/mame at the tag of the MAME here
(`mame0288`). Set `MAME_SRC` to its folder, outside the plugin:

```sh
export MAME_SRC=$HOME/mame-src
tools/mame-src.sh find junglek            # a set's driver: src/mame/taito/taitosj*
tools/mame-src.sh get junglek src/devices/cpu/z80/ 'src/devices/sound/ay8910*'
tools/mame-src.sh check                   # its version against the MAME here
```

A set's name stands for its driver's files, which can have another name
(`junglek` is `taito/taitosj`, as `mame -listsource junglek` says).
`find` with any other word lists the paths that have it. Every copy also
has `src/emu` and `src/lib/util`'s headers, which every driver uses:
`devcb.h`, the machine, the scheduler, the screen and `video/resnet.cpp`.

Take the driver's folder (`src/mame/<maker>/<driver>*`) and every device
its `#include` lines name (`src/devices/cpu/...`, `src/devices/sound/...`,
`src/devices/machine/...`), and the maker folder's shared files it uses
(Atari's `atarigen`, `atarimo`, `slapstic`; Namco's custom chips).
`get` adds to the copy each time, so follow the includes as you go.
Keep the copy out of the plugin's repository: the plugin has its own C
port of what it needs, with MAME's credits (below, "Licenses"). There
are no ROMs in MAME's repository.

### Match MAME exactly

Build the board (its CPUs, memory map, inputs and video and sound
registers) as code that compiles both for the cart and for the Mac, and
test it on the Mac against MAME's driver for the game, run headless.

Start from the kit's `lib/` (`lib/README.md`): the Z80, 8035, 6809 and
6800 as MAME 0.288 runs them, the SP0250 speech chip, and MAME's
scheduler for a board with several CPUs and timers. Each was checked
against MAME instruction by instruction inside a real plugin, so a
mismatch is in your board, not the CPU. They run one CPU or several from
one copy of the code (one Z80 core for both of Time Pilot's Z80s fits in
RAM once). The board's `.c` file sets each CPU's memory map and ports as
macros and includes the core, so its reads and writes are inlined.

For a 6809 board, `lib/m6809`'s `M6809_RESET_IN_RUN` gives MAME's reset
timing, `M6809_WRITE_CYCLES` with `m6809_write_cycles()` gives each
write's time, and `M6809_IDLE` with `m6809_idle_skip()` skips a wait
loop's turns without changing any frame (`lib/m6809/README.md`).

If a board takes a signal from the Z80's refresh cycle (Popeye's NMI
and watchdog enables come from I, on address bits 8 and 9), define
`lib/z80`'s `Z80_REFRESH(cpu, a)`. It is MAME's `refresh_cb`, with the
same address and cycle. Add `Z80_REFRESH_IF(cpu, a)` to skip the fetches
with nothing to do, such as `(a >> 8) != last_i`: on Popeye that costs
0.7% where calling it on every fetch costs 7%. Don't fake it with
`Z80_OPCODE` (`lib/z80/README.md`, "The refresh callback").

For a Z80 board, `lib/z80`'s `Z80_IDLE(cpu, pc)` skips a wait loop's
turns without changing any frame, as `M6809_IDLE` does for the 6809.
Define `Z80_IDLE_IF(cpu, pc)` to test the loops' first addresses, and
call `z80_idle_wait(cpu, &w)` from `Z80_IDLE`. Fill `w` from the ROM's
bytes with `z80_wait_loop()`, which knows NOP and JR loops, `DJNZ $`,
`DEC` and `JR NZ` counts, and `LD A,(nn)`, `LD A,(HL)` and `BIT b,(HL)`
polls. For a loop of the board's own, set `w.turn` and `w.r` by hand
(Jungle King's sound CPU waits at `00BF` for 91 cycles a turn). It
skips only when the CPU came round by itself, exactly one turn since it
was last at the top, and never while an interrupt, a HALT or an EI's
delay needs the core. Don't reach into `lib/z80`'s `PC` or
`service_attention` from `Z80_TRACE` (`lib/z80/README.md`, "Wait
loops").

Some boards' video makes registers the game reads. Jungle King's
`taitosj_v.cpp` works out which sprites touch each other and the layers
in `screen_update`, into `m_collision_reg`, which the game reads at
`$D400`-`$D403` and clears by writing `$D508`. The driver sets
`VIDEO_ALWAYS_UPDATE`, so MAME runs `screen_update` at every VBLANK, drawn
or not. Make them in the model at the same moment (the VBLANK timer's
callback, before the IRQ), every frame, from the video state at that
time, even when the cart skips the picture. Made only with the picture,
or a frame late, they send the game's logic another way, and the model
leaves MAME. They don't need the picture drawn: Jungle King tests each
sprite's rows as 16-bit masks of its drawn pixels against the masks of
the sprites and layers under it (`src/jkvid.c`, `jkvid_vblank()`), the
same pixels as MAME's pixel-at-a-time loops at a fraction of the cost.
Dump the registers in the mame-compare description (a `share` line, or
an `item` for a member), so a difference shows the frame it starts.

- **Trace**: `tools/mame-compare/mame-trace.sh game.desc out -roms
  game.zip -from F -frames N` traces each CPU, an instruction a line with
  its registers, for the frames after F up to N, with the compare's
  input script. It runs MAME headless with its debugger on (`-debug
  -debugger none`) and gives the debugger its commands from Lua
  (`trace.lua`). Write the same registers and PC from the model and
  compare the part before the first colon (`grep -v '^--'
  trace-maincpu.txt | cut -d: -f1`), from the frame the compare says
  first differs. The first different line is the bug. `-dasm TAG FIRST
  LAST` adds MAME's disassembly of that CPU.
- **Compare**: `tools/mame-compare` (its README). A description file
  names the CPUs' registers, the memory ranges and shares to dump at
  each VBLANK, the inputs a script can press, and the addresses whose
  writes to log (a sound chip's registers). `mame-dump.sh` runs MAME
  headless with its `dump.lua`, the model writes the same records with
  `mame_compare.h`, and `compare.py` gives each part's matching frames
  and first difference. Run a minute of attract mode, then a played
  game: the model's own bot plays, its inputs go into the script, and
  MAME plays the same script. `compare.py --taps` checks that the
  model's writes land at MAME's machine time, and `tapcheck.py` checks a
  write log against its dump. `dump.lua` handles MAME's quirks below: a
  soft reset runs it again, and `-debug` adds a `frame_done` at time 0.
- **Pictures**: every 60th frame, MAME's `screen:pixels()` beside the
  model's picture before scaling, and the console's picture from
  `tools/mame-replay.sh`. `pix2png.py` and `png256.py` turn them as MAME
  shows the game (`mame.rot`, which `dump.lua` writes).

A played game's inputs make a long `PC_SCRIPT`. Keep them in a file
(`test/game.script`, words apart by spaces or new lines) and pass
`PC_SCRIPT="$(cat test/game.script)"` (`docs/testing.md`).

The Time Pilot and Mr. Do! plugins (under "Where to look") have these
tests in `test/`: `trace.sh`, `compare.sh` with its Lua dump script,
`hudcheck.sh` for the margins and `armcount.sh` for the cost below.
Donkey Kong Jr., Star Trek and Robotron have them too, for boards with
an 8035, three CPUs, and a 6809 with blitters.

Details in MAME's driver that decide whether the model matches:

- **The ROM layout.** `ROM_LOAD` with `ROM_CONTINUE` puts the pieces of
  one file at several addresses. Donkey Kong Jr.'s program is three files
  in ten pieces. Copy the driver's table exactly.
- **The palette.** Many boards drive resistor networks from PROM bits,
  sometimes inverted by the monitor. Take the levels from MAME's palette
  function, not from a guess at the resistors, and check a few colours
  against MAME's `screen:pixels()`.
- **When the CPU is held.** A DMA that stops the CPU (Donkey Kong Jr.'s
  8257 copying the sprites) lets it go at the end of one of MAME's
  scheduler slices, not when the copy ends. The game's timing depends on
  it. Model MAME's rule, and let the Mac tests replay MAME's own holds.
- **The CPU clock.** MAME rounds a divided clock. Robotron's 6808 runs at
  3,579,545 / 4 rounded up, which moves a sound command by an
  instruction over a game.
- **Instructions that delay interrupts.** After some instructions (the
  6800's TAP, a CLI that clears the mask) MAME runs the next instruction
  before taking an interrupt. Do the same.

MAME's own tools have pitfalls:

| What | What to do |
|---|---|
| With `-debugger none`, a `-debugscript` is never read (MAME reads it only while the debugger is stopped) | give the debugger its commands from a Lua autoboot script, `manager.machine.debugger:command(...)`, as `mame-trace.sh` does |
| A trace's `tracelog` action writes to the trace of the CPU the debugger shows, with that CPU's registers, whichever CPU runs it, and the debugger's first stop shows the main CPU | one CPU with registers a run, shown with `debugger.visible_cpu`, after `debugger.execution_state = "run"`; `mame-trace.sh` does a run per CPU |
| `focus TAG` doesn't change the CPU `dasm` reads. It makes the debugger ignore every other CPU, so their traces stop | never use `focus`; give `dasm` its CPU: `dasm FILE,ADDR,LENGTH,1,:audiocpu` |
| The debugger reads numbers as hex, and a bare one can be a register (`A`, `BC`) | write `0x10` or `#16` |
| `screen:pixels()` looks the bitmap's pens up in the palette as it is when it's called, so frame n's picture is frame n-1's pens in frame n's colours | compare a model's picture made the same way: the last bitmap's pens through the palette as it is now |
| A ROT180 or ROT90 game's `.pix` pictures are the bitmap before MAME turns it | `pix2png.py` and `png256.py` turn them by `mame.rot`; `mc_pix_rot()` writes one for a model's `.pix`, and `--rot` overrides |
| The MCS-48's Lua state has no PSW | read it from the debugger's trace, or leave it out of the dump |
| An input set in frame n's `frame_done` is first read in frame n+1 | apply frame n's events after the model runs frame n (`mame_compare.h`); `frames_by_time` numbers frames by machine time when the script starts late |
| With `-debug`, `frame_done` runs once more, at time 0, before the first frame | don't count it (`dump.lua` doesn't) |
| An `-autoboot_script` runs again on a soft reset | guard its setup with a global (`if not _G.done then _G.done = true ... end`); `dump.lua` does |
| Not every address space or share has `read_range` | use it where there is one (the same bytes as `read_u8`), and `read_u8` otherwise, as `dump.lua` does |
| MAME stops in the middle of an instruction at a frame's end, so two dumps can differ for one frame | fail a compare only when a difference lasts two frames or more |
| Some coin circuits ignore the first coin after power-on | tap the coin once at the start of the script, as the Star Trek tests do |
| A Lua tap (`install_write_tap`) or frame notifier (`emu.add_machine_frame_notifier`) held only in a local stops after a while, at no particular frame (in Popeye: after 205 writes, or 101 frames). MAME removes it when Lua's collector takes the object it returned | keep every tap and subscription in a global table. `emu.register_frame_done` keeps its own function. `dump.lua` does both |
| `manager.machine.devices[":palette"]` has no colours | the palette is `manager.machine.palettes[":palette"]` (`pen_color`, `indirect_color`, `entries`). Dump it with a `palette` line |
| Scroll, flip, the palette bank, and RAM the CPU writes through a handler (Popeye's `m_background_ram`) are the driver's members, not memory shares, so a `share` or `range` line can't dump them | dump them with `item "name" : m_member FIRST LAST [BYTES]`, after listing the names with `devices[":"].items` and `emu.item(i).size` and `.count`. For RAM nothing can read back, add a `rebuilt` line from a `tap` (or `compare.py --rebuild`), with `mc_written_t` in the model (`tools/mame-compare/README.md`) |

To look at pictures, `tools/png256.py side OUT.png mame.png plugin.png`
puts two side by side with a third panel marking where they differ,
`sheet` makes a contact sheet of many, `halve` takes a 2x snapshot back
to 1x, and `zoom` blows up a sprite. `png256.py diff mame.pix model.pix
--out first.png` goes through two `.pix` files frame by frame and gives
each frame's count of differing pixels and the box around them. Each of
them takes a frame of a `.pix` file as `FILE.pix:FRAME`, the
`screen:pixels()` from `dump.lua` or a model's `mc_pix()` (the picture
the board model makes, or the one it sends the console), and
`pix2png.py` turns a whole `.pix` into PNGs. `lib/tms9918_rgb.h` has the
console's colours for previews a test writes itself. The kit's tools need
only Python's standard library, with no numpy or PIL, so a port's own
tools can do the same: `import png256` reads and writes PNGs.


### The sound board

Run the sound CPU in the model too (Donkey Kong's 8035, a Konami board's
Z80 and AY chips), and mix what it makes into one sample stream at the
lists' rate for the three-tone DAC. Sounds made by circuits instead of a
chip, as Donkey Kong's walk, jump and stomp are, can be synthesized from
MAME's discrete model of the circuit (MAME's sound code is BSD-3; credit
it). Record the game in MAME with `-wavwrite` and the plugin with
`MAME_WAV`, and compare their loudness with `tools/wavlevel.py` and their
shape by ear and by lining the two up.

MAME often runs a synthesizer circuit far faster than the cart can.
Star Trek's sound board runs at 2 MHz in MAME. The plugin runs it at two
steps a sample, about 11,900 a second, and stays within 0.2 dB of MAME's
level:

- integrate each square wave exactly over the step (the part of the step
  it's high), instead of sampling it
- average a noise generator's bit over the step
- convert each filter to the step's rate (the same cutoff, recomputed
  for the new step)
- where a filter is switched in and out, weight it by how long it's in
  during the step

A speech chip that makes its own samples (an SP0250, a TMS5220) can run
exactly, and each of the cart's samples is the mean of the chip's
samples it covers.

An AY-3-8910 or YM2149 is `lib/ay8910`. Build each chip's config from
the driver's machine config: the clock, AY or YM, `set_flags`,
`set_resistors_load` and the port callbacks. `set_flags` replaces the
default `AY8910_LEGACY_OUTPUT`. An `AY8910_SINGLE_OUTPUT` chip needs a
`table3d`, which chips with the same flags and load can share. Give
`ay8910_data_w()` the tick MAME's stream has got to: keep a `made` tick
for each chip, and raise it to `sched_ticks(sched_now(), rate) + 1` on
each write that changes a register (or writes register 13), from a
50 Hz timer started at power on, and on a change of an output's gain. A
reset is `ay8910_reset(c, made)`. Make the samples with
`lib/ay8910/aycart.h`. `aycart_init()` takes `lib/arcade`'s list
(`ARC_PCM_PERIOD_T`, `ARC_PCM_N`, `ARC_CONSOLE_HZ`), 2 bins a sample,
the 15 Hz high-pass and the plugin's DAC levels. `aycart_ticks()` gives
each bin's ticks for `ay8910_run()`. Apply the route gains and RC
filters (`ay8910_rc_k()` at `aycart_bin_hz()`) to each bin's means, and
give the mean of a sample's bins to `aycart_sample()`, which takes the
resting level off and returns the `int16_t` for `arc_dac_samples()`.
Budget about 0.5 ms a list for a three-output AY and 0.7 ms for a
single-output one. Its README has the details, "The cart's samples".

A board that loads the AY's outputs with resistors and leaves the sound
to MAME's netlist (`AY8910_RESISTOR_OUTPUT`, as Popeye does) needs
`lib/ay8910/aynet.h`. Give it each output as a leg from the netlist file
(the supply, the load to ground, the series resistor, its capacitor, the
mixing resistor) and the output node's loads. Call `aynet_tables()` once
after `ay8910_init()`, then `aynet_bin()` with each bin's mean currents
to get the output node's voltage. It leaves out the output node's own
capacitor and the stage after it, and the high-pass stands in for the
coupling capacitor.

An AY whose ports drive something else, such as Jungle King's DAC on
one AY's port A with its volume on port B through a resistor ladder,
needs `lib/ay8910/aydac.h`, because the lib calls `port_w` at once and
never queues it. Call `aydac_init()` before `ay8910_init()`, since the
chip's reset writes 0xFF to its ports. In `port_w`, push each change
with the CPU's time in the AY's clock (`aydac_push()`). For each bin,
`aydac_bin()` applies the changes up to the bin's end at their times
through the board's own `apply()` and gives each level's mean. Work the
ladder out with `aydac_r1()` (MAME's `DISCRETE_DAC_R1`) and the DAC with
`aydac_dac()`.

A board short of RAM with single-output AYs can build with
`-DAY8910_SMALL_3D=1` and give `cfg.table3d_small` (969 floats, 3.9 KB)
instead of `cfg.table3d` (19.6 KB). The levels are the same, apart from
one float step at three unusual loads, for about 1.5% more time.

Compare the plugin's sound with MAME's with `tools/samplecmp.py
mame.wav cart.s16`, where `mame.wav` is MAME's `-wavwrite` and
`cart.s16` is the plugin's samples as raw int16 from its Mac host. It
gives both levels, the lag, the correlation and how far the difference
is under MAME's. Popeye's are 0.977 and 13.4 dB. Two runs silent all
through, such as an attract mode, count as a match. If only one is
silent, it fails.

A Namco board's wavetable chip (the 3-voice WSG of Pac-Man and Galaga,
Mappy's 15XX, Rolling Thunder's CUS30) is `lib/wsg`. Give it each
register write with MAME's sample index for it, call `wsg_update()` from
a 50 Hz timer, and make each list's samples with `wsg_pcm()`, or with
`wsg_run()` and `wsg_pcm_out()` when other sounds mix in. It matches
MAME tick for tick and costs about 2% of the M33. Its README says how to
time the writes and set the gain.

### Is it fast enough

A list is 16.77 ms of the console's time, 2.52 million cycles at 150 MHz,
for the board, its sound and the picture. The simulator can't say: it
runs far faster than the M33. `tools/armcount/` can: put a list's work in
a copy of its `bench.c`, build it with `build.sh` and the plugin's flags,
and `armcount.py` runs it in Unicorn and charges the M33's book times per
instruction (`docs/testing.md`, "Fast enough on the cart"). armcount
keeps the cart's microsecond timer and cycle counter too, so a plugin
that stops its picture at a time budget benches the same way: read the
clock through a function of the plugin's own, `time_us_32()` on the
cart and `bench_us()` (`tools/armcount/benchclock.h`) in the bench.
`tools/armcount/host.sh` builds the same bench for the Mac or Linux.
Time Pilot averages 12.8 ms a list this way, worst 15.5, and Donkey
Kong about 14. Keep one CPU core for both
of a board's Z80s (`lib/z80` and `lib/z80lite` do), so it fits in RAM once. If a busy picture can't keep
up, send part of it now and the rest next list (Donkey Kong caps a
picture at 96 changed tiles) rather than slow the game. Count late lists
in the plugin's note (`cvf_note`), since only the cart has the last word.

The picture is usually the biggest cost, more than the CPUs:

- Redraw only what changed: the tiles that changed and the blocks under
  sprites, the bands of a scaled picture with a changed line in them, the
  8-pixel runs whose pixels changed.
- Give the picture a budget a list. Robotron spends about 0.8 million
  cycles on it, and a picture that needs more (the whole screen changes
  between waves) carries on at the next list from that frame's lines. It
  comes a few frames late, and no list is late.
- On the M33 a 64-bit divide costs about 100 cycles. newlib's `memset`
  is quick (4 KB in 2,400 cycles), but `memcmp` of 16 bytes takes 100
  cycles, or 226 when a pointer isn't word-aligned. For short keys in a
  hot loop, compare four `uint32_t` loaded with `memcpy` (63 cycles), as
  `lib/nescv` does (`docs/testing.md`, "Fast enough on the cart").
- A delay loop in the game's code (Robotron's sound ROM spends a third
  of its time in `DECA` / `BNE`) can run all but its last turn at once,
  which leaves the board as running each instruction would. Check that
  against the full run.
- A hook for the Mac tests must not change the board's state. One in
  Donkey Kong Jr. hid a bug that blanked the score.

## Memory and the build

An arcade plugin runs out of RAM before it runs out of time. All of it,
code included, runs from the 507 KB of SRAM, and `.bss` must end below
`0x2007EC00`. Each link prints how much is left:

```
jungle_king: RAM to 0x2007ea60: code 220,148, constants 22,072, data 340, .bss 276,184; 416 bytes free below 0x2007EC00
```

When it doesn't fit, the build says by how much and lists the biggest
variables and functions. For the rest, read the map file the build
writes beside the ELF (`build/NAME.elf.map`). Skip the "Discarded input
sections" at the top. After "Linker script and memory map", each line
under `.text`, `.rodata`, `.data` and `.bss` is one input section, with
its address, its size and the object file it came from.
`arm-none-eabi-nm -S --size-sort build/NAME.elf | tail -20` gives the
biggest symbols.

In a plugin that runs from RAM, `.time_critical` is part of `.text`, so
moving code there costs nothing and saves nothing. It matters only with
`XIP`, where everything outside it stays in flash. Put there only what
runs while the console waits: the board's CPU core, and the picture's
and sound's hot loops. Popeye marks its board, picture and sound that
way (`PP_HOT`, `PPCV_HOT`, `PPSND_HOT`).

| What | Size |
|---|---|
| the frame kernel's buffers in the SDK | about 64 KB |
| the screen kernel's buffers in the SDK, and a `cvs_t` (its canvas is about 49 KB) | about 64 KB and 66 KB |
| core 0's stack | 2 KB |
| a copy of the console's pattern and colour tables | 12 KB |

- The stack is small, so a big array is `static`, never a local.
- Pack tables. Donkey Kong Jr. keeps its tiles' rotations in 16 KB
  instead of 64, and its copy of the console's screen in 24 KB instead
  of 48, by scaling a band at a time.
- Build the emulator's files with `-O3 -fno-data-sections`, set per file
  in `CMakeLists.txt` (`set_source_files_properties`), the rest with
  `-O2`, and the card and start-up code with `-Os`. The SDK's
  `-fdata-sections` puts each variable in a section of its own, so GCC
  loads each one's address separately. Without it, GCC reaches all of a
  file's variables from one base address, which is faster in a hot loop.
- With GCC 9 a global without `static` and without a value is a COMMON
  symbol. A linker script of your own (for a cycle counter, say) needs
  `*(COMMON)` in its `.bss`.
- Emulator cores usually call `malloc`: add `HEAP`, call
  `cvheap_reserve()` first, and watch `cvheap_largest()`.
- Remove `printf` and file I/O from the core, or point them at your own
  functions. A stray `fprintf` pulls in about 19 KB of newlib.
- Build the core with `-O2` or `-O3`, and its vendored code with its
  warnings off. Keep the core in `vendor/` with a `VENDORED.md` that lists
  your changes.
- `lib/z80` is about 100 KB at `-O3`. `-DZ80_COMPACT` takes 15 KB off
  for 2% of its speed, and `-DZ80_COMPACT=2` takes 34 KB off for a
  third (`lib/z80/README.md`).
- `lib/z80lite` is 34 KB and a little faster than `lib/z80`. It runs
  whole instructions, so it can't stop where MAME's timeslices do. That
  is fine for a sound CPU or a console's Z80, not for a board that has
  to match MAME cycle for cycle (`lib/z80lite/README.md`, "Which Z80").
- If it doesn't fit below `0x2007EC00`, try `-Os` for cold code first.
  `XIP` (run from flash) is the last step, and the code that talks to the
  console still has to be in RAM (`cvxip.h`).

Add it up before writing the board. Popeye's first build didn't fit:
`lib/z80` (100 KB), the frame kernel's 64 KB, a 57 KB picture buffer,
lib/arcade's 25 KB of screen copies, and 70 KB of ROMs as they are on
the chips, before the board's own tables. What got it under:

- **The ROMs through a scratch buffer.** Read the files into a big
  buffer the game needs only later (the picture's), decode them into
  the board's own arrays (decrypted, nibbles together, only the parts
  it reads), and let the game have the buffer back. A set bigger than
  the buffer goes in groups, each decoded before the next is read
  (`lib/arcade/arcroms.h`: `arc_roms_place()`, then `arc_roms_load()`
  with the room after the group).
- **A pointer, not a copy.** A ROM the board reads as it is can stay
  where it was loaded, if that place stays its own: keep a pointer to it
  in the board's state instead of copying it out.
- **Graphics at the bits they have.** Four-colour sprites decoded to a
  byte a pixel take four times what they need. Keep them at 2 bits a
  pixel (`lib/scalen/scfit.h`'s `scfit_sprite_half2()` does it for
  sprites drawn at half size), or decode each one as it's drawn.
- **`-DZ80_COMPACT`**, for 15 KB at 2% of the speed (above).

Jungle King's 0.1.0 was 856 bytes over, and these got it 416 bytes
under:

- It works the DAC's volume out when the port changes, instead of
  keeping a 1 KB table.
- It keeps the lines' change marks in the card's file system RAM, which
  the game doesn't use while it runs.

Its first build fitted by having no canvas (its messages are spans),
using the board's state as the ROM loader's scratch before `jk_init()`,
sharing the file system's RAM with the game's buffers, building the Z80
core with `Z80_COMPACT=1`, and having the collision pass read the live
tile maps instead of a copy. A board with single-output AYs can also
take 15 KB off with `AY8910_SMALL_3D` (above).

## Testing on the Mac first

Compile the core and your encoder for the Mac against the kit's models.
`sim/run.sh`, `test/host/build.sh` and `test/run.sh`'s `run` take the
same options for code outside `src/`: `--src` for your own files,
`--vendor` for the core's (built without UBSan and warnings, so its
habits don't bury your reports; ASan stays on), `--include` and
`--define`, all relative to the plugin's folder:

```sh
sim/run.sh src --vendor '../vendor/core/*.c' --include ../vendor/core \
    --define CORE_OPTION=1 --headless --ms 3000 --shot /tmp/shot.png
```

Put the same options on the plugin's `run` lines in `test/run.sh` and
`sim/test.sh`, so its tests build it the way the cart does. Then:

- play it in the simulator with a game the user owns, from a folder given
  as `--card`;
- look at `--shot` pictures against what the machine would show;
- add a block to `test/run.sh` so the encoder's lists are checked
  against the real kernel in MAME.

Every MAME step needs the ColecoVision BIOS. MAME calls it `coleco.zip`,
a zip holding `313_10031-4005_73108a.u2` (8,192 bytes, CRC 3aa93ef3).
The kit can't include it, so ask the user which folder has theirs, and
pass it as `MAME_ROMPATH`:

```sh
MAME_ROMPATH=/path/to/folder/with/coleco.zip test/run.sh
```

Without it, `test/run.sh` skips the MAME steps, and it, `loudness.sh`,
`mame-replay.sh` and `mame-controllers.sh` all say what's missing: no
`MAME_ROMPATH`, a folder that isn't there, no `coleco.zip` in it, or a
`coleco.zip` without the BIOS in it (`tools/mame/bios.sh`). The game's
own ROMs work the same way: the plugin's tests read them from a path in
the environment (Time Pilot's `TP_ROMS` names MAME's `timeplt.zip`), skip
those runs without it, and say so.

Never commit or attach a game, a BIOS or a ROM. Tests read them from the
user's own folders, and README files tell users where to put their games
on the card (`HOME`) and which files the plugin opens (`OPENS`).

## Licenses

The core's license usually decides the plugin's. GPL and LGPL code needs
the README to link to the source of the exact release (the tag), and
every core, font and table that isn't yours goes in the README's credits
and `THIRD-PARTY.md`, with its license.

Check every folder of an emulator, not just its top `LICENSE`. Many
bundle parts under other terms, and some of those can't go out with
the rest. Marat Fayzullin's CPU cores (his Z80 is in NeoPop, fMSX and
others) allow no commercial use, and old MAME code (before 2016) had a
non-commercial license too. A license with that kind of extra limit is
incompatible with the GPL, so a GPL emulator that bundles one can't be
released with it as it is, even as a free plugin.

Replace such a part before the first release:

- A Z80: use `lib/z80` (MAME 0.288's, BSD 3-Clause) behind the
  emulator's own Z80 calls, as a small glue file. Build it with
  `-DZ80_COMPACT` if RAM is short (`lib/z80/README.md`). If the
  emulator only needs whole instructions, `lib/z80lite` (MIT) is a
  third the size.
- If that doesn't fit, or for another CPU, write one from the chip's
  documentation, not from the part it replaces, and check it against
  the kit's core for that CPU in `lib/` (or MAME's) instruction by
  instruction: run both on the same code
  (random instructions, then the game's own driver) and compare the
  registers, flags, cycles and writes after each one. For a Z80,
  `lib/z80`'s `Z80_TRACE` is the place: it's called before each of its
  instructions, so run one of yours there and compare. Keep the check in
  the plugin's `test/` and run it before each release.
- Delete the old part from `vendor/`, so it isn't in the repository at
  all, and say so in the emulator's `VENDORED.md`: what was taken out,
  why (its license), and what replaces it.

Then record it in `THIRD-PARTY.md`. The replacement is either your code
under the plugin's license (say so in the paragraph above the table:
"its Z80, `src/myz80.c`, is the plugin's code, GPL-2.0-or-later") or a
row for `lib/z80` with MAME's BSD 3-Clause (or for `lib/z80lite`, MIT,
the Parrot Cart contributors). Don't list the part you removed, since it
isn't in the release.
