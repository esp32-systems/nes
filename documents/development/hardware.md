# The hardware

From nesdev.org's wiki, and the test cartridges that its people have made.

| | NTSC | PAL | Dendy |
| --- | --- | --- | --- |
| The master clock | 21.477272MHz | 26.601712MHz | 26.601712MHz |
| A cycle of the processor | 12 of it, 1.79MHz | 16, 1.66MHz | 15, 1.77MHz |
| A dot of the picture | 4 | 5 | 5 |
| Lines | 262 | 312 | 312 |
| The interrupt is at line | 241 | 241 | 291 |
| Cycles in a frame | 29780.5 | 33247.5 | 35464 |

A line is 341 dots, 256 of them seen, and 240 lines are seen. On NTSC every other frame is a dot shorter, if there is a picture.

| | |
| --- | --- |
| `0000` | 2K of RAM, four times |
| `2000` | The picture chip's eight registers, 1024 times |
| `4000` | The sound's, the sprites' DMA (`4014`) and the pads (`4016`, `4017`) |
| `4020` | The cartridge : `6000` is usually RAM, and `8000` its program |

The picture chip has memory of its own : 8K of patterns in the cartridge, 2K of name tables, 32 colours and 256 bytes of sprites. The cartridge decides where the name tables are.

The VS. System is in `source/components/nes/src/nes_arcade.c`.
