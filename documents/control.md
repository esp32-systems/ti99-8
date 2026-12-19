# control.py : controlling the emulator from the PC

`scripts/control.py` drives the emulator on the board, through its USB-C port (the one the log uses), or on the PC (`-r`), started with `-control`. `make emulators` copies it to `build/control`. It needs pyserial for the board (`pip install pyserial`).

The emulator on the PC : a cartridge put on its storage and put in.

```
build/ti99_8 -storage store -control &
build/control -r put "build/cartridges/Parsec (1982)(Texas Instruments)[PHM 3112].ti8" ti99_8/parsec.ti8
build/control -r cart ti99_8/parsec.ti8
build/control putall build/cartridges ti99_8          (all the cartridges onto the board's SD card)
```

The board : a cartridge copied onto its SD card, put in and started, with nothing pressed on the board. `-f` (fastboot) gets past the title screen and chooses the cartridge's first program, `[D]` on the menu (A - C are Extended BASIC II, the p-System and the speed). It takes about 15 seconds, most of it the title screen's start up.

```
build/control put "build/cartridges/Defender (1983)(Atari).ti8" ti99_8/defender.ti8
build/control cart -f ti99_8/defender.ti8
build/control boot b                                  (the p-System, without a cartridge change)
Defender
Started : DEFENDER
build/control screen                                  (the game's own screen)
```

| Option | |
| --- | --- |
| `-r` | The emulator on the PC (127.0.0.1:6565) |
| `--port <port>` | The board's port (default `/dev/ttyACM0`, or `COM3` on Windows), or `tcp:host:port` |
| `-w` | `type` : wait until it is all typed |
| `-t <seconds>` | How long `-w` waits (30) |
| `-v` | Show what is sent |

| Files on the storage | |
| --- | --- |
| `ls [dir]` | List |
| `get <file> [local]`, `put <local> [file]` | Copy from, copy to (put makes the file's folders if need be) |
| `putall <local dir> [dir]` | Copy every file in a directory to one on the storage (made if need be), skipping those there already at the same size |
| `rm <file>`, `mv <old> <new>`, `mkdir <dir>` | Delete (a file or an empty directory), rename, make a directory |

| The TI-99/8 | |
| --- | --- |
| `cart [-f] [-b <letter>] [file]` | The cartridge in ; with a `.ti8` on the storage, put it in and reset. `-f` (`--fastboot`) : then start it, past the title screen and its first program chosen from the menu. `-b` (`--boot`) `<letter>` : the same (it implies `-f`), choosing that letter from the menu |
| `eject` | Take the cartridge out and reset |
| `type <text>` | Type, as `-type` : `\n` is ENTER, `\p` a second's pause |
| `key <key> ...` | Press keys of the PC's keyboard for 60ms, the emulator's own too : `key f10 down enter`. f1-f12, up down left right pageup pagedown enter esc tab space delete backspace minus equals lbracket rbracket semicolon quote comma period slash a-z 0-9 |
| `status` | Running or paused, typing, the menu up |
| `screen` | The screen's text, 24 lines |
| `shot [file]` | The picture (without the menu), as a PPM file (640 x 480) |
| `sound` | The SN76496 : each tone's frequency and attenuation |
| `boot <letter>` | Reset, get past the title screen, and choose from the menu : `a` Extended BASIC II, `b` the p-System, `c` set speed, `d` on the cartridge's programs |
| `reset`, `pause`, `resume` | |

| The TMS9995 and memory (numbers in hex : `$`, `>` or `0x` may go before them, `#` for decimal) | |
| --- | --- |
| `regs [reg=value ...]` | PC WP ST, R0-R15 (in the workspace), the mode (4A or 99/8) |
| `peek <address> [n]`, `poke <address> <byte> ...` | Logical memory, as the CPU sees it (peek has no side effects : a GROM or VDP port is not read) |
| `ppeek <address> [n]`, `ppoke <address> <byte> ...` | Physical memory, 24 bit : ppeek reads RAM and ROM ($FF for anything else), ppoke RAM only |

The board's log is off while it talks, and comes back when it finishes (or after 10s of silence).

## The protocol

A command is a line of text : a word, then its arguments, separated by spaces. Every number, name or data is in hex (names and data as two hex digits a byte), so nothing needs quoting. The reply is a line : `OK`, perhaps a space and the answer, or `ERR` and a message. `HELLO` starts (`OK TI99CONTROL 1`), `BYE` ends. The commands are listed at the top of `machine/apps/ti99_8/control.c`. It is old/dai-computer's protocol, with the DAI's own commands replaced by the TI-99/8's.
