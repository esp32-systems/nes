# The tests

`python3 source/tests/gametank/run.py` needs `build/gametank`, and nothing else. It runs on the PC, and GitHub runs it too. Its programs are in it, and `assembler.py` makes cartridges of them. It checks :

- The RAM's banks, the framebuffer's pages and the sprites', and cartridges of each size.
- Every pixel of 15 blits, against a slow and simple blitter in Python : flipped, repeated, clipped, see through, and across all four quarters.
- That a blit takes the cycles that it should, and its interrupt.
- The length of a frame, and the VIA's timer.
- Every pixel of the picture, both ways, and its sides.
- The sound processor's speed, its tone at three rates, its NMI, `wai`, and that a masked interrupt is lost.
- Flash : banks, writing, bypass, its identity, erasing, and what is saved. The same for a battery's RAM.
- Every button, and the keys, through `control.py`.

With a directory, it then runs each cartridge there, and checks that it draws something :

```
python3 source/tests/gametank/run.py build/roms/gametank
```

The 65C02 has its own : `make -C source/components/cpu65c02/test`. It downloads Klaus Dormann's.
