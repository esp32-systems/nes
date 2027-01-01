# Changes

## 1st January 2027 : version 1.4

- **Ctrl-F11 opens the menu**, and closes it. It was Print Screen, which Windows and Linux use for a picture of the screen. Print Screen is now an ordinary key.
- **The Windows and Linux downloads have `control.py`**, which works the emulator from a script or the command line. It needs Python 3. `control.md` has its commands.
- `install.md` explains the launcher, which keeps several emulators on the board.

## 1st January 2027 : version 1.3

- **On the SD card, everything but the ROMs is in `/software/nes`**, which was `/nes`. Move yours, or it won't find them. That is the games, the disks, and the settings. The ROMs stay in `/systems/roms/nes`.
- **On the PC, a file is started by its name by itself**, as the last thing on the line. `-start` is for one on the storage. `usage.md` has them.
- The parts that the emulators have in common are in one place, https://github.com/esp32-systems/components, as `source/shared`. Nothing is different to use. A `git clone` needs `--recurse-submodules`, or the first `make` fetches it.

## 29th December 2026 : version 1.2

- **Street Fighter II - The World Warrior and Poker III (Sachen) run.** The usual copies of both name the wrong kind of board, so one was black and the other's picture was scrambled. Poker III's patterns are also in another order in the file.
- **A quick tap of Scroll Lock always stops it for the debugger**, and quick taps of the debugger's own keys work too. One that was let go before the debugger looked was missed.
- **Games on the SD card are looked for in `/nes`**, not `/roms/nes`. Move yours, or it won't find them.
- **The light gun's cross is only there in a game that reads the gun.** It came in every game, once the mouse had moved. If a game's doesn't appear, the menu's "Light gun" can be "Always a cross".
- **The network code follows a page that has moved on the PC too**, as it does on the board. Nothing here opens pages yet.
- **The lists of files show everything.** What can't be used here is grey, after the rest.

## 28th December 2026 : version 1.1

- **Shift-Pause goes to the launcher's menu**, and so does Ctrl-Alt-AltGr with Shift, on a board that has the launcher.

## 27th December 2026 : version 1.0

- **The first version.** A NES, Famicom, PAL NES and Dendy : the processor and picture to the cycle and the dot, the sound with that of the cartridges that had their own, about 170 kinds of board, what games save, gamepads for four, the light gun, the arcade machine with one processor, a menu and a debugger.
