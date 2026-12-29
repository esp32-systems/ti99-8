# control.py

`source/scripts/control.py` controls the emulator from a PC, while it runs. It is the same for all of these emulators. What is only for this one is in `machine.py`, beside it.

- **The board** is controlled through its USB-C port, the one that it is programmed by. It needs pyserial (`pip install pyserial`). `--port` is for a port that isn't /dev/ttyACM0. The board's log is off while it talks.
- **The PC version** has to have been started with `-control`. Then use `-r`, or `--port tcp:localhost:<port>` for another port.

```
python3 source/scripts/control.py <command> ...         the board
python3 source/scripts/control.py -r <command> ...      the PC version
```

`-h` lists the commands. `-t <seconds>` is how long `run` waits, and `-v` shows what is sent.

Numbers are in hex (`$` or `0x` may go before them, `#` for decimal), but counts of frames and seconds are in decimal.

## Files

| Command | What it does |
| --- | --- |
| `ls [dir]` | list the storage (SD card) |
| `get <file> [local]` | copy a file from the storage |
| `put <local> ... [file\|dir/]` | copy a file to the storage, or several into a directory |
| `rm <file> ...` | delete files, or empty directories |
| `mv <old> <new>` | rename a file |
| `mkdir <dir>` | make a directory |
| `putall <local dir> [dir]` | copy a directory, and those in it, skipping files there already at the same size |
| `roms [local dir]` | put the ROMs in /systems/roms/ti99-8 (from build/roms/ti99-8) |

## Disks, tapes and cartridges

| Command | What it does |
| --- | --- |
| `cart [name \| -]` | what cartridge is in, or change it |
| `start <file>` | put in a cartridge that is on the storage, and start it |
| `try <local>` | copy a file from the PC to the storage, and start it |

## The machine

| Command | What it does |
| --- | --- |
| `reset` | turn it off and on |
| `pause` | stop it |
| `resume` | and let it go on |
| `run <frames>` | run that many frames (in decimal), then pause |
| `status` | paused or not, and the frame count |
| `speed [n]` | show or set the speed : 1-16 times, 0 flat out |
| `bench [seconds]` | run flat out for a time (default 10) : its speed |
| `cores [seconds] [speed]` | what each core is doing (default : 10 seconds, real speed) |
| `50hz [off \| on]` | a TMS9129, or a TMS9118 ; changing it resets |
| `expansion [off \| on]` | the 128K of expansion RAM ; changing it resets |
| `boot <letter>` | reset, and choose from the menu : a TI Extended BASIC II, b the p-System, c set speed, d (and on) the cartridge's programs |
| `sound` | what was played in the last 10ms |

## Memory and registers

| Command | What it does |
| --- | --- |
| `peek [real] <address> [count]` | show memory, as the CPU sees it ; real : physical memory, by its 24 bit address |
| `poke [real] <address> <byte> ...` | change memory |
| `regs [reg=value ...]` | show the registers, or change them (PC WP ST R0 R1 R2 R3 R4 R5 R6 R7 R8 R9 R10 R11 R12 R13 R14 R15) |

## Keys and joysticks

| Command | What it does |
| --- | --- |
| `key <keys> ...` | press keys, one after another. Those joined with + go together (ctrl+shift+a) ; scroll is the debugger's |
| `type <text>` | type it ; \n is RETURN |

## The picture

| Command | What it does |
| --- | --- |
| `shot [local]` | save the display, as a PNG file (default shot.png), or a .ppm |
| `menu` | the emulator's menu, as text |
| `screen` | the text on the screen |

Old words that still work : `cartridge` (cart), `play` (try), `ppeek` (peek real), `ppoke` (poke real), `program` (start), `text` (screen).

A script can use it too : `import control`, `link = control.Link("tcp:localhost:6565")`, then `control.Run(link,[ "type","hello\n" ])`.
