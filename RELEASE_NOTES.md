The first release.

- Galaga from your own MAME 0.288 set, with `51xx.bin` and `54xx.bin`. Put `galaga.zip` in `/GALAGA` on the card and the plugin in `/PLUGINS/ARCADE`.
- The board runs as MAME runs it: its three Z80s, its custom chips and its sound. One or two players can play, with the console's controllers or USB pads on a powered hub.
- The play area is scaled to 3/4. The scores, credits and the ships in reserve are on the left at the arcade's size, and the stage badges are on the right.
- The picture changes up to 30 times a second. If the console reads something wrong off the cart, the picture puts itself right within a few seconds.

It's made with MAME 0.288's Galaga driver and chips (BSD 3-Clause), the Parrot Cart plugin template and SDK (MIT), TinyUSB (MIT) and the Raspberry Pi Pico SDK (BSD 3-Clause). The README and THIRD-PARTY.md have the full credits. The plugin has no ROMs in it.

Source: https://github.com/plasticbugs/parrot-plugin-galaga/tree/v0.1.2
