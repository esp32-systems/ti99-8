# Enhancements

Where the emulator goes beyond, or differs from, a real TI-99/8 : what is added, and why. The machine itself is emulated as it was ; these are on top of it, or stand in for hardware that is not there.

## In the machine

| | A real 99/8 | Here |
| --- | --- | --- |
| Memory | 64K DRAM ; more needed a memory card in the PEB | The 128K expansion RAM ($010000-$02FFFF) is always fitted (`-noexpansion` takes it out) : Extended BASIC II has 193529 bytes free |
| Disk | An HX5102 Hexbus drive (slow, 5.25" disks) | DSK1-DSK4 are directories on the SD card (`ti99_8/dsk1` ...), files in the TIFILES format, answered at once (drive.c). A `dskN.dsk` sector image is read and written by sector (commands $12 / $13) : the p-System's disks, DSK1 its #4 and DSK2 its #5 (documents/pascal.md). The catalog : `OPEN #1:"HEXBUS.CA.101",INPUT,DISPLAY,FIXED 80`, a line a file |
| Cartridges | The cartridge port | `.ti8` files (documents/cartridge.md) loaded from the SD card (F7) : GROMs may be 8K (GRAM dumps), bank switched ROMs up to 64 banks, Mini Memory's RAM kept across resets |
| Speed | 10.738635MHz / 4 | `-speed` and the menu : 10% - 1000% |
| 4A character sets | 4A cartridges that read the console's character sets from the 4A's GROM 0 addresses (>04B4, >06B4, >0874), not through the pointers at >004C - >0050, get garbage | The Pac-Man fix (grom.c) : when cartridge ROM code (>6000 - >7FFF, 4A mode) sets the system GROM's address in one of those tables, it is moved to the same place in the 99/8's ; a read of >0017 from there gets >96, which Ms. Pac-Man checks for that console. 7 cartridges require this |
| Video | TMS9118 / TMS9129 | A V9938, the TMS9918 colours set at reset ; only the TMS9918 modes are used |

## Around the machine

| | |
| --- | --- |
| The menu (F10) | Load or remove a cartridge, reset, sound, speed, the debugger, quit. F7 : the cartridge loader |
| The debugger | The TMS9995 : code, registers, memory, breakpoints, single step ; CY the cycles run in the current frame |
| control.py | The board or the PC emulator driven from the PC : files on the SD card, cartridges, typing, keys, the screen, screenshots, registers and memory (documents/control.md) |
| Headless runs | `-headless -time -screenshot -wav -state -type -load` on the PC, for the checks (make test) |
| Gamepads | USB gamepads as the two joysticks |
| The keyboard | A PC keyboard by position ; the arrows, backspace, escape, delete and insert as their FCTN keys, CAPS LOCK as ALPHA LOCK |

## Ideas

Not done ; for later, if wanted.

- File level access to `.DSK` images (the 4A's disks), so their files can be used without converting them.
- A catalog of DSKn from Extended BASIC II without the `HEXBUS.CA.10n` file.
- The RS232 Hexbus device on the board's UEXT serial port (`-serial` on the PC).
- Saving and loading the whole machine's state.
