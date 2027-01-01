# Using it

It is a NES, or a Famicom : a 6502 at 1.79MHz with the sound in the same chip, a picture chip, two pads and a light gun.

## On a PC

```
make -C source/nes emulator
build/nes -load game.nes
```

It needs a C compiler, CMake and SDL3. `build/nes --help` lists the options.

| | |
| --- | --- |
| `<file>` | Start this file, from anywhere on the PC. It can be before or after the options |
| `-start <file>` | A cartridge on the storage |
| `-load <file>` | One from anywhere on the PC |
| `-region <r>` | `auto`, `ntsc`, `pal` or `dendy` |
| `-shape <n>` | Pixels : 0 square, 1 as wide as a television's, 2 all the width |
| `-edges` | Hide the 8 rows at the top and at the bottom |
| `-sprites` | All the sprites in a line, not only 8 |
| `-four` | The adapter for four players |
| `-turbo` | The processor as fast as there is time for |
| `-speed <n>` | Times real speed, 1 to 16. 0 is flat out |
| `-press <text>` | Hold pads' buttons, for tests. `--help` has an example |
| `-frames <n>` `-screenshot <file>` `-dump <file>` `-dumpppu <file>` `-samples <file>` | Run for so long, then save the picture, the memory, the picture chip's memory or the sound |
| `-storage <dir>` `-headless` `-control [port]` `-debug` | Where the "SD card" is, no window, `control.py`, and start in the debugger |

## Starting a game

A game is a `.nes` file, or a `.zip` with one in it : [roms.md](roms.md). On the board's SD card, put them in `/software/nes`. On a PC, they can be anywhere below the directory that it is started from, which is its "SD card".

If there isn't one in, it shows a list to choose from. After that Ctrl-F11 opens the menu, and "Cartridge" has the same list. A letter goes to the next name that starts with it. The game that was in is there again the next time.

## The pads

| | Player 1 | Player 2 | A USB gamepad |
| --- | --- | --- | --- |
| Direction | Arrows | W A S D | Its pad, or left stick |
| A | X, or the space bar | H | The bottom or right button |
| B | Z | G | The left or top button |
| Select | Tab | R | View, or Back |
| Start | Return | T | Menu, or Start |

"Keys" in the menu changes the two players over, or turns the keys off. The first USB gamepad is player 1, and works as well as the keys. With "Players" at four, the third and fourth gamepads are the others.

**The light gun is the mouse.** Move it in a game that uses a gun, and a cross appears where it points. It may only come once the game itself starts, after its menu. If it never does, set "Light gun" in the menu to "Always a cross". Any button is the trigger. Point off the picture for games that want you to shoot away from the screen.

**In an arcade game (VS. System), Select puts a coin in.** Then Start.

## The emulator's own keys

| | |
| --- | --- |
| Ctrl-F11 | The menu |
| Scroll Lock | The debugger |
| Ctrl-Escape | Turn it off and on |
| Ctrl-F1 | Its reset button |
| Ctrl-F12 | Turbo |

## The menu

Arrow keys move and change, and Return chooses. What you choose is kept in `nes.cfg`, which is in `/software/nes` on the board.

- **Television** : NTSC is America's and Japan's, 60 pictures a second. PAL is Europe's, 50. Dendy is the Russian copy's. "Automatic" is as the cartridge says, but few old files do : [roms.md](roms.md).
- **Pixels** : square, as wide as a television's (they were wider than they were high), or all the display.
- **Top and bottom 8 rows** : most televisions hid them, and some games leave rubbish there.
- **Sprites in a line** : a real one shows 8, and some games flicker because of it. "All" stops most of that. A few games hide things with the limit, and look wrong.
- **Cartridge's own sound** : some Famicom cartridges had more sound in them. A NES didn't play it.
- **Turbo** gives the processor all the time that there is.
- **Volume**, and **Speed**.

## Saving

A cartridge with a battery saves in a file beside it, `game.sav` for `game.nes`, about a second after the game has saved. Delete it to forget what is in it. With `-load`, it is on the storage.

A game that uses passwords doesn't save.

## The debugger

Scroll Lock stops it, and shows the instructions, registers and memory. Its keys are the same in all of these emulators.

| | |
| --- | --- |
| Scroll Lock | Stop, and go on |
| F5 or Escape | Go on |
| F7, F8 | One instruction, or over a `jsr` |
| F9 | A breakpoint at the address at the top, or none |
| F1 | Its reset button |
| F2 | Back to the PC |
| 0 to 9, A to F | Type the address of the instructions. With Shift, of the memory |
| Up, Down | The memory shown, a screenful back or on |
| F3 | Memory that the processor can't see. Again : as it sees it |
| F4, F6 | With F3, the page before, and after |
| Tab | Hold it to see the game |

Page 0 of F3 is the picture chip's memory, 1 its sprites, and from 2 the cartridge's program, 8K each.

| | |
| --- | --- |
| `LN` `DT` | The line and the dot that the picture chip has got to. 0 to 239 are the picture |
| `V` `T` | Its address, and the one being made |
| `CM` | Its control and mask registers |
| `PRG` | Which 8K of the program is at `8000`, `A000`, `C000` and `E000` |
| `C0` `C4` | Which 1Ks of patterns it has, from 0 and from `1000` |
| `CY` | The processor's cycles since this frame began |

## Controlling it from the PC

`source/scripts/control.py` controls the emulator from a PC while it runs : the board, over its USB-C cable, or with `-r` the PC version, if that was started with `-control`. In the Windows and Linux downloads it is beside the emulator, as `control.py`, and needs Python 3. It copies files, starts games, presses buttons, points the gun, takes pictures, reads and changes memory, and measures the speed. [control.md](control.md) has all its commands, as `-h` does.

## The launcher

On a board with the launcher, which keeps several systems in its flash, **Shift-Pause goes to the launcher's menu**, and so does Ctrl-Alt-AltGr with Shift. The machine is stopped at once, as when the board is reset. Without the launcher it does nothing.
