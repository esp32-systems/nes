# Using it

It is a GameTank : a 65C02 at 3.58MHz, another at 14.3MHz for the sound, a blitter that draws the picture, and two gamepads.

## On a PC

```
make -C source/gametank emulator
build/gametank -load game.gtr
```

It needs a C compiler, CMake and SDL3. `build/gametank --help` lists the options.

| | |
| --- | --- |
| `-start <file>` | A cartridge on the storage |
| `-load <file>` | One from anywhere on the PC |
| `-television` | Only show what a television does |
| `-turbo` | The processor as fast as there is time for |
| `-speed <n>` | Times real speed, 1 to 16. 0 is flat out |
| `-press <text>` | Hold gamepads' buttons, for tests. `--help` has an example |
| `-frames <n>` `-screenshot <file>` `-dump <file>` `-samples <file>` | Run for so long, then save the picture, the memory or the sound |
| `-storage <dir>` `-headless` `-control [port]` | Where the "SD card" is, no window, and `control.py` |

## Starting a game

A game is a cartridge, a `.gtr` file. On the board's SD card, put them in `/roms/gametank`. On a PC, they can be anywhere below the directory that it is started from, which is its "SD card".

If there isn't one in, it shows a list to choose from. After that Print Screen opens the menu, and "Cartridge" has the same list. A letter goes to the next name that starts with it. The game that was in is there again the next time.

**A 32K game starts at once. One of 2M takes about a second on the board.**

## The gamepads

A pad has a direction, A, B, C and Start.

| | Player 1 | Player 2 | A USB gamepad |
| --- | --- | --- | --- |
| Direction | Arrows | W A S D | Its pad, or left stick |
| A | Z, or the space bar | G | The bottom button, or the top |
| B | X | H | The right button |
| C | C | J | The left button |
| Start | Return | T | Start |

"Keys" in the menu changes the two players over, or turns the keys off. The first USB gamepad is player 1, and works as well as the keys.

## The emulator's own keys

| | |
| --- | --- |
| Print Screen | The menu |
| Scroll Lock | The debugger |
| Ctrl-F12 | Turbo |
| Ctrl-Escape | Restart, as if it was turned off and on |

## The menu

Arrow keys move and change, and Return chooses. What you choose is kept in `gametank.cfg`, which is in `/gametank` on the board.

- **Picture** : "All of it" is the 128 x 128 that a game draws. "As a television" is the 100 rows in the middle, and larger, as nothing at the top and bottom could be seen on a real one. Some games leave rubbish there.
- **Processor** : "Turbo" gives it all the time that there is. A slow game is smoother. One that counts its own time goes too fast.
- **Volume** and **Speed**.

## Saving

Games save in their cartridge. The cartridge's own file isn't changed : what is different goes beside it, about a second after the game has saved. It is in `game.flash` for `game.gtr`, or `game.sav` if the cartridge has a battery. Delete that to forget it.

**A new version of a game doesn't use an old one's `.flash`**, and writes over it when it saves.

With `-load`, they are on the storage.

## The debugger

Scroll Lock stops it, and shows the instructions, registers and memory.

| | |
| --- | --- |
| F7, F8 | One instruction, or over a `jsr` |
| F9 | Stop at the address at the top, or not |
| F10 | The sound processor, or the main one again. Each has its own stopping place |
| F2 | Back to where it is |
| F3, then F4 and F6 | Memory that the processor may not see : all the RAM, the sound's, the framebuffer, the sprites, then the cartridge |
| 0 to F | Type an address. With Shift, for the memory below |
| Tab | Hold it to see the game |
| F1 | Restart |
| F5 or Escape | Go on |

## Controlling it from the PC

`source/scripts/control.py` controls the emulator from a PC while it runs : the board, over its USB-C cable, or with `-r` the PC version, if that was started with `-control`. It copies files, starts programs, presses keys, takes pictures, reads and changes memory, and measures the speed. [control.md](control.md) has all its commands, as `-h` does.

```
control.py shot   save the display, as shot.png
```
