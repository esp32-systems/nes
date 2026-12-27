# ROMs, and games

**It needs no ROMs.** A NES has none : everything is in the cartridge.

None are here, and none can be. Nearly all games are still somebody's, even if they can't be bought. Some new ones, called homebrew, are free, and say so where their authors have put them.

## The files it takes

| | |
| --- | --- |
| `.nes` | The usual one. Its first 16 bytes say what board it is for. Both kinds, iNES and NES 2.0 |
| `.unf` `.unif` | The other kind, with the board's name in it |
| `.zip` | With one of those in it. The first is used |

Not `.7z`, and not `.fds`, which are disks.

## Files that are wrong

Many old files have a wrong start, as somebody typed it in. Some 75 of those are known, and are put right when they are loaded : another board, a picture that repeats the other way, or a battery that isn't mentioned. The list is `source/components/nes/src/nes_known.c`. The file isn't changed.

**If a game shows nothing, or rubbish, try another copy of it.** One with `[!]` in its name is usually right.

**A European game may need PAL.** An old file seldom says so. It is used if the name has `(E)`, `(Europe)` or the name of a country there. Otherwise choose it in the menu.
