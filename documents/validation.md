# What it was checked with

On the PC, on 25th December 2026, unless it says otherwise.

| | |
| --- | --- |
| Cartridges | 252 of the TI-99/4A's, each started from the menu and run for 30 seconds, with some keys. Their memory, VRAM, registers and cycles are the same as with the version before the reference design. Three of them, Connect Four, Hangman and Yahtzee, now have pictures, and didn't then |
| Looked at | Parsec, Defender, Hunt the Wumpus, Connect Four, Hangman, Yahtzee, Black Hole. Alpiner, Munch-Man, TI Invaders, Pac-Man and Mini Memory were seen in the version before |
| Extended BASIC II | Programs typed in, saved, loaded and run. Files of each kind, and the catalogue |
| The p-System | The 4A's Filer, Editor and Compiler : a program typed in, compiled and run |
| Speech | `CALL SAY` and `CALL SPGET`, by the frames spoken |
| The CPU | 179 checks against TI's data manual |
| The ROMs | TI's own source, assembled here, gives the same bytes as the ROMs |
| The Windows version | Built. Run under Wine |
| The board | The version before the reference design ran on it, and its sound and speech were heard, on 19th December 2026. This one has only been compiled |

## Files on a 4A's disk image

`python3 source/tests/runtests.py images`, on the PC, 26th December 2026. `xdm99.py` (from xdt99, which isn't ours) makes a 90K disk with three files on it. Extended BASIC II reads one and deletes it, writes a text file and a relative file, saves its program, loads it again, and lists the disk. Then `xdm99.py` finds the right files on the disk, with nothing wrong, and those that weren't touched are unchanged.
