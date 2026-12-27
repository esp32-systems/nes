# What was tried

27th December 2026. The tests and the 2093 games were on the PC. On the board, the owner played some games with a gamepad, and says that it is all right.

## The tests

`python3 source/tests/nes/run.py` : none is wrong. `development/tests.md` says what they check.

## Test cartridges by others

263 files, from the collection that nesdev.org's people keep. 104 put an answer in memory that says they passed. Many of the rest only show one, or are for looking at.

| | |
| --- | --- |
| Those that fail | Three, which are for another maker's MMC3 or for MMC6 |
| The 10 of the PAL sound | Pass, with `-region pal` |
| The 8 that want the reset button | Pass |

## Games

2093 files of the owner's, nearly all American, and some Japanese and unlicensed. 12 more are `.7z`, which weren't tried. Each ran for 1500 frames, with the same buttons pressed at the same times here and in MAME 0.289, and then the pictures were compared, allowing for the colours.

| | |
| --- | --- |
| Run | 2089 |
| Refused, with a message | 4 : three for the arcade machine with two processors, and one for an exercise bicycle |
| Picture within 1% of MAME's | 1505 |
| Within 5% | 1708 |
| MAME gave no picture | 4 arcade games, which were looked at by themselves |
| Others | 377, and Claude looked at 369 of them. Nearly all are the same scene a moment earlier or later. In about ten it is MAME's that is wrong. Those that were wrong here were put right, but one |

That one is a copy of Uchuusen Cosmo Carrier made for a copier (mapper 6) : its stars are the wrong shapes.

So the games start, and were in play by then or in a menu that the buttons led to. They weren't played through.

- Duck Hunt was played with the light gun by a script, which hit ducks.
- The Legend of Zelda, Kirby's Adventure and Final Fantasy made their `.sav` files.
- There was sound from Super Mario Bros. 3, Mega Man 2 and Castlevania III, at a sensible level.
- Two of the games say that they are European, so PAL has mostly been tried with the test cartridges.

## Speed

On the PC it is about 60 times real speed. On the board, all at 60 frames a second, with every one drawn :

| | Core 1 |
| --- | --- |
| Duck Hunt, Rad Racer 2, Mega Man 2 | 40% |
| Super Mario Bros. 3 | 43 to 52% |

Core 0, which has the processor, was 51% used by Super Mario Bros. 3 in its first level.

## The Windows version

It builds, and under Wine it drew the same picture of Super Mario Bros. 3 as the Linux one, to the pixel.
