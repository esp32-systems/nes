# The tests

`python3 source/tests/nes/run.py` needs `build/nes`, and nothing else. It takes 20 seconds, and GitHub runs it too. Its programs are in it, and `assembler.py` makes cartridges of them. It checks :

- The processor : flags, going round pages, undocumented opcodes, `brk`.
- The length of a frame, on each kind of machine.
- The picture : where tiles and sprites are, their colours, scrolling, 8 in a line, sprite 0's hit, the name tables, and reading `$2007`.
- The sound : the pitch of each channel, volume, lengths, samples, its interrupt, and one cartridge's own.
- 31 boards : that each bank goes where it should, and MMC3's interrupts, never a line late.
- Files : saving, `.zip`, NES 2.0, UNIF, wrong headers, and rubbish.
- Every button, four players, a coin, the gun, reset, and the keys through `control.py`.

With a directory, it then runs each cartridge there, and checks that it draws something.

## Test cartridges by others

They are much stricter, but aren't ours to have here. nesdev.org's wiki lists them, under "Emulator tests". Most put their answer at `$6000` : 0 is right, and text follows. `../validation.md` has which were run.

```
build/nes -headless -speed 0 -frames 1500 -load test.nes -dump memory -screenshot 1.ppm
```

Some want the reset button when `$6000` is `81` : `control.py reset button`.

## Comparing games with MAME

MAME runs a `.nes` file with `mame nes -cart game.nes`. A Lua script can press the same buttons on the same frames and take a picture. The colours differ, so compare which pixels are the same as each other, not what they are. A game that is a frame or two out looks different and isn't wrong : look at the pictures.
