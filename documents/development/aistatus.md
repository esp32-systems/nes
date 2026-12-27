# Where it has got to

**Version 1.0 is released**, and its own files were tried on Linux, Windows (Wine) and the board, where it keeps to full speed (26th December 2026).

For whoever picks this up. Read it first, then `plans.md`.

**It works on the PC and the board**, at full speed : the author's test programs and all 41 of the games that were found play. `../todo.md` has what is left, and `../validation.md` what was tried. Nobody has listened to the sound.

## The rules

- `/aux/systems/common/reference.md` is how everything is done here.
- **The board isn't yours.** The owner has to say, each time.
- **No games are in the repository.** `../roms.md` says which could be, and why.
- The author's emulator is MIT, and its colours are used (`NOTICE`). The FPGA version is GPL : facts only.

## Things that would catch you out

- The sound processor has a task of its own on the board, and none on the PC. A fault in the queue between them only shows on the board. `../components/gametank.md` has how it works, and why its memory is copied.
- Its task is below the drawing one. The other way round, half of the pictures were lost when it was busy.
- The openFPGA package's RUPTUS is really BATTLOT.
- `tests.md` has the tests. Try GameTank Racing on the board after any change to the speed : it is the busiest.
