# The machine, and its cartridges

| | |
| --- | --- |
| `nes_machine.c` | Memory, the picture chip's registers, DMA, interrupts, and what happens when |
| `nes_run.c` | Frames at the right speed, in step with the display if it can be |
| `nes_cartridge.c` | Files, and saving |
| `nes_known.c` | Files whose start is wrong |
| `nes_mapper.c` | What all the boards use : `MAPPrg8()`, `MAPChr1()`, `MAPMirror()`... |
| `nes_nintendo.c` | Nintendo's boards, and those with a copy of MMC3 |
| `nes_mmc5.c` | MMC5 |
| `nes_famicom.c` | Konami's, Namco's, Bandai's, Irem's, Jaleco's, Taito's and Sunsoft's |
| `nes_simple.c` | Those with a register or two, and many games in one |
| `nes_other.c` `nes_copies.c` | Those that nobody licensed |
| `nes_arcade.c` | The VS. System : coins, switches and colours |
| `nes_extra.c` | The sound chips in cartridges |
| `nes_sound.c` `nes_video.c` `nes_palette.c` `nes_pads.c` | |

## A new board

It is a row in one of the tables (`mappersSimple[]` and the others) :

```
{ 87,"Jaleco",reset,write,writeLow,readLow,event,wait },
```

`write` is for `8000` up, and `writeLow` and `readLow` for `4020` to `7FFF`. `event` is called when `mapEventAt` comes, and `wait` says how many of the picture's line 12 rises may pass before it interrupts. Any can be `NULL`. If it is in UNIF files, its name goes in `boards[]` in `nes_cartridge.c`. Then a row in `BOARDS` in `source/tests/nes/run.py`.

The notes on each are at nesdev.org's wiki, by its number.

## Time

The processor runs until the first thing that could matter : the end of the frame, a board's counter, a rise of line 12, or that the sound has waited long enough. `MCHPlan()` works out when.

## Three things that need care

- **MMC3's counter** goes down when the picture chip's line 12 rises, if it was low for a while. It is right to the dot. `MMC3Wait()` says how far off it is, so that the processor is only stopped for it when it could interrupt.
- **The time that writes to the picture chip take** : `$2001` and the second write to `$2006` act 2 and 3 dots late.
- **The picture chip's first frame.** A real NES's ignores four of its registers then. Here it is only `$2000`, so that nothing interrupts a game that isn't ready. A Famicom game by Namco checks its cartridge then with `$2006`, and stops if that doesn't work.
