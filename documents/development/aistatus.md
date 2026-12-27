# Where it has got to

For whoever picks this up. Read it first, then `plans.md`.

**It works on the PC, and on the board at full speed.** Every test cartridge that should pass does, and `../validation.md` has what became of 2093 files of games.

## The rules

- `/aux/systems/common/reference.md` is how everything is done here.
- **The board isn't yours.** The owner has to say, each time.
- **No games are in the repository, nor pictures of them.** The owner's are for testing only.
- MAME and other emulators may be run to compare with. Their source isn't copied.

## Things that would catch you out

- The sound has a task of its own on the board, and none on the PC. A fault in the queue between them only shows on the board.
- A cartridge is put right by `nes_known.c` if its CRC-32 is there, so a header that you change by hand may be ignored. NES 2.0 ones never are.
- A game that differs from MAME by a frame or two isn't wrong. Look at the pictures before changing anything, and run the test cartridges after.
- Few old files say that they are PAL. The name is looked at.
- `-press` : `t` is select and `s` is start.
