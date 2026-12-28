# Tests

`python3 source/tests/runtests.py` does all of these, in about 20 seconds. A name after it does only that one.

| Test | What it checks |
| --- | --- |
| `cpu` | 89 programs, against TI's data manual. It needs `asl` |
| `memory` | The decoder and the mapper |
| `vdp` | The video chip's address, and its masks |
| `turtle` | The p-System's assembler and linker make TI's Turtlegraphics again |
| `start` | The start up, the title, its colours, and the menu |
| `basic` | A program typed in and run, and a note's frequency |
| `carts` | Hunt the Wumpus, Defender and Mini Memory |
| `storage` | Files and the catalogue |
| `images` | Files on a 4A's disk image. It needs xdt99, whose `xdm99.py` makes the disk, and checks it afterwards |
| `speech` | The frames spoken, and how long it is heard |
| `pascal` | The p-System's Filer, Compiler and Editor |
| `control` | `control.py`'s commands |

Those needing things that aren't in the repository say SKIP if they aren't there : the cartridges are in `build/cartridges`, and the disks in `documents/reference`. The ROMs must be in `build/roms/ti99-8`.

`source/tests/testdisplay` tries the display on its own, by eye.
