# Sources

| Source | |
| --- | --- |
| The author's manual, https://gametank.zone/manual | The registers, memory, and how to program it |
| The wiki, https://wiki.gametank.zone | The same, cartridges and gamepads |
| The drawings of the board, in github.com/clydeshaffer/gametank | The lengths of a line and a picture, the blitter's counters, the sound's counter and the DAC |
| The author's emulator, github.com/clydeshaffer/GameTankEmulator, commit `fe1fff3` | Which quarter of the sprites is seen, the sides of the picture, a battery cartridge's `SAVE`. **Its colours are used** : MIT. The rest was read, and not copied |
| The author's SDK, github.com/clydeshaffer/gametank_sdk | How programs use the flash, the pads and the sound processor. None is used |
| The version for the Analogue Pocket, github.com/mee55237/openfpga-gametank | Facts only, as it is GPL |
| What is published of Micron's M29F160FT | The numbers it gives. Its commands are as the SDK uses them, with the others of that family, from memory |

`hardware.md` has what they said.

## Code from the owner's other projects

| | |
| --- | --- |
| `jupiter-ace` | Everything that isn't here |
| `neo6502` | `cpu65c02`, changed : there can be two, and a time is the end of an instruction, not its start. Its debugger has both |
| `bbc-master` | `via`, as it was |

`blitter`, `acp`, `flash` and `gametank` are new. `gametank_run.c` and `gametank_video.c` started from the Ace's.

## Code by others

| | |
| --- | --- |
| `gametank/src/gametank_palette.c` | The author's colours, from `gametank_palette.h` of the emulator, MIT |
| `display/src/lt8912b.c`, `esp_lcd_lt8912b.h` | Espressif's HDMI bridge driver, Apache 2.0 |
| `common/src/font.c` | From the Neo6502 firmware, MIT |
| `storage/src/usbkey.c` | By Veselin Sladkov and the owner. It has no licence notice |
| TinyUSB, ESP-IDF, esp_codec_dev | Downloaded when building |

**The licence is MIT** (`LICENSE`), with the parts by others in `NOTICE`.
