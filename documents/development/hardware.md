# The hardware

From the author's manual and wiki, the drawings of the board, and two emulators (`sources.md`). Where they differ, it says which was used.

- A W65C02S at 3.579545MHz, and another, for sound, at four times that : 14.318MHz.
- A line is 227 cycles and a picture 262 lines, so 59474 cycles, or 60.18 pictures a second. (The author's emulator has 59659 : 60 a second exactly.)
- The NMI is at the start of a picture's first line. The picture starts at the 17th, two lines to a row.
- A television gets as far as row 122, and shows about 100 rows. The sides have the colour of the last pixel of each row.

## Memory

| | |
| --- | --- |
| `0000` | 8K of its 32K of RAM |
| `2000` | Registers, below. Only four address lines are used, so they are there 128 times |
| `2800` | A 6522 VIA. Its IRQ is the processor's |
| `3000` | The sound processor's 4K |
| `4000` | The blitter's registers, or a page of the framebuffer, or 16K of the sprites |
| `8000` | The cartridge |

## Registers

| | |
| --- | --- |
| `2000` | Written with anything : reset the sound processor. It starts when the counter next ends |
| `2001` | Written with anything : its NMI |
| `2005` | Bits 0 to 2 the sprites' page (of 64K), 3 the framebuffer page that is drawn in, 4 and 5 clip across and down, 6 and 7 the RAM |
| `2006` | Bit 7 the sound processor runs, the others the time between its interrupts |
| `2007` | Below |
| `2008` `2009` | The gamepads |

`2007`'s bits, from bit 0 :

| | |
| --- | --- |
| 0 | `4000` has the blitter's registers, and it can draw. 0 : `4000` is memory |
| 1 | The framebuffer page that is shown |
| 2 | The NMI is wanted |
| 3 | The blitter draws a colour, not a sprite |
| 4 | 0 : a sprite repeats every 16 pixels |
| 5 | `4000` is the framebuffer. 0 : it is the sprites |
| 6 | The blitter interrupts when it is done |
| 7 | Colour 0 is drawn. 0 : it can be seen through |

## The blitter

`4000` to `4007` are VX, VY, GX, GY, width, height, start and colour. Bit 7 of the width or height flips it. A colour is written upside down (all its bits inverted).

- It draws one pixel each cycle, from the one after `start` was written, whatever it draws, so 128 x 128 takes 16384.
- Any write to `start` ends its interrupt. Bit 0 starts it.
- At a row's end it uses VX, GX and the width as they are then.
- Without clipping, 128 to 255 are on the other side.
- A flip inverts all 8 bits of GX or GY, so a program writes them inverted too.
- Width 0 is 256 pixels. Height 0 is one row. (From the drawings. No program here does it.)
- **The 16K of sprites at `4000` is the quarter that the blitter last drew from.** The drawings suggest that its counters go one row further than its last pixel. The author's emulator uses the last pixel, and so does this.

## The sound processor

It has 4K, at every address. The top address line, as it writes, puts the byte in the DAC's latch. A counter, loaded from `2006`, ends every so many of the main processor's cycles : take its bits 6 to 0, put bit 0 again on the end, and add one. So `FF` is 256, which is 13982 a second. Each end :

- gives the DAC what is in its latch,
- interrupts it, for four of its cycles only, so that is lost if interrupts are masked.

## The gamepads

They are a Mega Drive's. Reading one turns its select line over, and puts the other's low. 0 is pressed.

| | Bits 5 to 0 |
| --- | --- |
| First | Start, A, up, down, 0, 0 |
| Second | C, B, up, down, left, right |

Bit 7 is the select line. (The author's emulator has 1 for that, and for the two zeros.)

## Cartridges

| | |
| --- | --- |
| 8K, 16K, 32K | At the end of memory, and again below |
| 2M flash | `C000` has the last 16K, and `8000` any of the 128 |
| 2M and 32K of RAM | The same. It has `SAVE` 16 bytes from its end |

The bank goes through the VIA's port A : a rising edge on bit 0 takes a bit from bit 1, and one on bit 2 uses the last 8. With RAM, bit 7 clear is RAM, and bit 6 which half.

The flash is an M29F160FT : `flash.c` has its commands. Its sectors are 31 of 64K, then 32K, 8K, 8K and 16K.

## Colours

3 bits of hue (yellow, orange, red, magenta, violet, blue, cyan, green), 2 of saturation and 3 of brightness. Hues with no saturation are all grey, so there are 200.
