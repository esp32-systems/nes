# The chips

## `cpu2a03`

A 6502 without decimal mode. `a03_execute.h` is the core, and is included by the machine that uses it, with macros for memory. Every cycle reads or writes something, in the right order, even those whose value isn't used, as a register may see them. All the undocumented opcodes are there.

Time is `a03.cycle`. The machine says when an interrupt's line goes low, as a time, perhaps before it happens. The core looks at that at the end of an instruction's last but one cycle, as the chip does.

`debugger` is its debugger. The machine gives it `DBGSetMachine()` : how to read memory, seven lines of its own, and reset. A line is names and values with a tab between each, `"LN\t%d\tDT\t%d"`. `DBGNewFrame()` says that a frame begins, for the cycles that it shows.

## `ppu2c02`

It does nothing until something needs it : the processor uses a register, or the cartridge changes a bank. Then `PPURun()` brings it up to that time, to the dot. Mostly that is whole lines, which are quick. A line that is stopped in is done in pieces, by the same code.

So a game that changes nothing in the picture costs little, and one that changes something in the middle of a line is right to the dot.

## `apu2a03`

`apu_timing.c` is what the processor can see : lengths, the interrupt and the samples' DMA. Nothing is counted : each has a time. `apu_sound.c` is what is heard. They are apart because the sound is made on the board's other core.

## `ym2413`

The FM chip that one cartridge has a kind of (VRC7). From `msx-turbor`.
