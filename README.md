# TI-99/8

An emulator of the TI-99/8, the TMS9995 home computer TI designed in 1983 as the TI-99/4A's successor and never released. One source tree builds two versions :

- **Board :** the Olimex ESP32-P4-PC, with HDMI, a USB keyboard and gamepads, sound, and storage on the SD card.
- **PC :** the same emulator on SDL3, which can also run headless for tests.

## What it does

- The whole machine from MAME's ROM set : the TMS9995 CPU, the AMIGO mapper and the decoders, the 64K DRAM and the 128K expansion RAM, the 99/8 and the 4A modes, the four GROM libraries, the VDP (a V9938, used as the TMS9118), the SN76496 sound, the TMS9901 with the keyboard and two joysticks.
- TI Extended BASIC II and the menu, as built in.
- Speech : the TMS5220 and its vocabulary ROMs (`CALL SAY`).
- The Hexbus, with DSK1-DSK4 as folders on the SD card (TIFILES files), and the Hexbus devices directly.
- 4A cartridges : 268 converted to the emulator's `.ti8` files, chosen with a loader (F7), bank switched ROMs, Mini Memory's RAM.
- A menu (F10) : cartridges, reset, sound, speed (10% - 1000%), and a CPU debugger.
- A control link (`build/control`) over the board's USB-C port, or TCP on the PC : files to and from the SD card, keys, typing, the screen, cartridges.
- The UCSD p-System IV.12, built in, with the 4A's p-System disks : its Filer, Editor and Pascal compiler.

Not yet : the cassette, the PEB and its cards.

## Documents

| | |
| --- | --- |
| documents/use.md | Using it : the keys, the menu, cartridges, the storage, the command line |
| documents/files.md | Files from Extended BASIC II : the disks, the Hexbus, with examples |
| documents/control.md | `build/control` : the board (or the PC) from the PC's command line |
| documents/cartridge.md | The `.ti8` cartridge format |
| documents/hardware.md | The TI-99/8's hardware, as learnt and as emulated |
| documents/memory.md | The memory : the mapper, the decoders, the maps |
| documents/tms9995.md | The CPU emulation |
| documents/enhancements.md | Where the emulator differs from, or goes beyond, a real TI-99/8 |
| documents/pascal.md | The p-System (UCSD Pascal) : starting it, its disks, compiling and running a program |
| documents/pascal/ | TI's p-System manuals, typeset |
| documents/develop/ | The work : plan.md (the stages), aistatus.md (where it is), ucsd.md (the p-System's plan), bugs.md, notes.md (the brief) |

## Building

```
cd machine/apps/ti99_8
make emulator          # the PC version : build/ti99_8 (at the top)
make compile           # the board firmware
make upload            # compile, and write it to the board (/dev/ttyACM0)
```

From the top directory : `make emulators` builds the PC version, and `make test` builds it and runs the checks (scripts/test.py).

The board needs PlatformIO (ESP-IDF). The PC version needs CMake and SDL3.

The cartridges : `scripts/convertcarts.py <zips> <dir>` makes the .ti8 files from 4A cartridge dumps (TOSEC style zips), `scripts/groupcarts.py <dir>` sorts them into folders by letter, and `build/control putall <dir> ti99_8` copies them to the board's SD card.

## Sources

- **ROMs :** documents/roms (MAME's ti99_8 set ; its README.md says what each is).
- **References :** MAME, Ninerpedia and the 1983 TI documents (WHTech, ti99.eu). No code was taken from them.
- **ROM source :** rom-source holds TI's 99/8 source, rebuilt byte for byte into the ROMs and the system GROMs with tools/as9995.
- **Code :** the board / PC framework and the VDP come from earlier projects of the same author.
