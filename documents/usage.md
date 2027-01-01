#  Usage

`install.md` is for putting a ready made version on. This is for building it, and using it.

## Building it

```
make -C source/ti99_8 run             build it for the PC, and run it (disks/ is its SD card)
make -C source/ti99_8 emulator        only build it : build/ti99_8
make -C source/ti99_8 windows         the Windows version, built on Linux : build/windows
make -C source/ti99_8 compile         build it for the board
make -C source/ti99_8 upload          and put it on the board
```

The ROMs have to be found first : see `roms.md`.

## Starting

It starts at the TI-99/8's title. Any key gives its menu : TI Extended BASIC II, the p-System, the speed, and then the programs of the cartridge, if one is in. The cartridge that was in last time is put in again.

- `files.md` is how to save and load.
- `pascal.md` is the p-System.

## Keys that aren't the TI's

| Key | Does |
| --- | --- |
| Ctrl-F11 | The menu |
| Scroll Lock | The debugger |
| Ctrl-Escape | Turn it off and on |
| Ctrl-F12 | As fast as it will go, on or off |

## The keyboard and joysticks

Keys are where they are on a US keyboard. These are different :

| TI-99/8 | PC |
| --- | --- |
| FCTN | Alt, either |
| ALPHA LOCK | Caps Lock. The TI's ROM does the locking : each press turns capitals on or off |
| FCTN E, S, D, X : up, left, right, down | The cursor keys. Backspace is left too |
| FCTN 9 : BACK | Escape |
| FCTN 1 : DELETE, FCTN 2 : INSERT | Delete, Insert |

FCTN 4 is CLEAR, which stops a program, and FCTN = is QUIT.

Gamepads are joysticks 1 and 2, in the order they are plugged in. Any of the four buttons is fire.

## Cartridges

They are `.ti8` files (`components/cartridge.md`), in `/software/ti99-8` on the SD card, in any folders you like. `source/scripts/convertcarts.py` makes them from dumps of TI-99/4A cartridges, and `groupcarts.py` puts them in folders by letter.

## The menu

The machine stops while it is open. Up and down move, Return chooses, and left and right change a setting. Escape or Ctrl-F11 closes it. Gamepad 1 works it too.

| Item | |
| --- | --- |
| Restart | As turning it off and on. The cartridge stays in |
| Cartridge | The list of them. Page Up and Page Down move faster |
| Television | 60Hz, a TMS9118, or 50Hz, a TMS9129. Changing it restarts |
| Expansion RAM | 128K, or none. Changing it restarts |
| Speed | Normal, 2, 4 or 8 times, or turbo |

The settings and the cartridge are kept in `ti99_8.cfg` (in `/software/ti99-8` on the board's SD card).

## The debugger

| Key | Does |
| --- | --- |
| F1 | Reset |
| F2 | The disassembly back to the PC |
| F5, Escape or Scroll Lock | Run |
| F7 | One instruction |
| F8 | One instruction, or all of a BL, BLWP or XOP |
| F9 | A breakpoint at the top of the disassembly, or none |
| 0-9 A-F | The disassembly's address ; with Shift or Ctrl, the memory's |
| Up, Down | The memory, a screenful back or on |
| Tab | Held, the machine's own picture |

## The command line

`build/ti99_8 <file>` starts a file from anywhere on the PC, and `-start <file>` one that is on the storage.

On the PC, `build/ti99_8 --help` lists the options. For instance, Extended BASIC II, with a line typed in :

```
build/ti99_8 -storage disks -boot a -type 'PRINT 6*7\n'
```

`-headless`, `-frames`, `-screenshot`, `-state` and `-dump` are for tests.

## Controlling it from the PC

`source/scripts/control.py` controls the emulator from a PC while it runs : the board, over its USB-C cable, or with `-r` the PC version, if that was started with `-control`. In the Windows and Linux downloads it is beside the emulator, as `control.py`, and needs Python 3. It copies files, starts programs, presses keys, takes pictures, reads and changes memory, and measures the speed. [control.md](control.md) has all its commands, as `-h` does.

```
control.py shot   save the display, as shot.png
```

## The launcher

On a board with the launcher, which keeps several systems in its flash, **Shift-Pause goes to the launcher's menu**, and so does Ctrl-Alt-AltGr with Shift. The machine is stopped at once, as when the board is reset. Without the launcher it does nothing.
