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

## License

BSD-3-Clause. Source: <https://github.com/plasticbugs/parrot-plugin-galaga>
