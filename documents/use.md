# Using the emulator

The same emulator runs on the Olimex ESP32-P4-PC board and on the PC. It starts at the TI-99/8's title screen : press a key for the menu of what is built in (TI Extended BASIC II, the p-System, the speed) and of the cartridge in, if any.

## The keyboard

The keys are taken by position from a US layout keyboard, so the TI's keys are where the PC's are : the letters, digits, `= - [ ] ; ' , . / \` and `` ` ``. Some PC keys have no TI key of their own and give FCTN with a key :

| PC key | TI key | |
| --- | --- | --- |
| Shift (left, right) | SHIFT | |
| Ctrl | CTRL | |
| Alt (either) | FCTN | |
| Caps Lock | ALPHA LOCK | held down while Caps Lock is on |
| Enter | ENTER | |
| Arrows | FCTN E, S, D, X | up, left, right, down |
| Backspace | FCTN S | left |
| Escape | FCTN 9 | BACK |
| Delete | FCTN 1 | DELETE |
| Insert | FCTN 2 | INSERT |

The others the TI has (FCTN 4 CLEAR, FCTN = QUIT, FCTN 3 ERASE ...) are Alt and the key.

## The joysticks

USB gamepads are the TI's joysticks 1 and 2, in the order they are plugged in : the stick or the D-pad, and any of the four buttons (A, B, X, Y) for fire. The board and the PC both take them.

## The emulator's keys

| Key | |
| --- | --- |
| F10 | The menu : load a cartridge, remove it, reset, the sound on or off, the speed, the CPU debugger, quit (on the PC). Up / Down choose, Enter does it, Left / Right change the sound and the speed, Escape or F10 closes it. |
| F7 | The cartridge loader (below) |
| F6 | Stop, into the CPU debugger (F5 runs on ; F7 steps, F8 steps over a call, F9 sets a breakpoint, F2 goes back to the PC, F1 resets, Tab held shows the machine's screen) |

The machine stops while the menu is up.

## Cartridges

Cartridges are `.ti8` files (documents/cartridge.md). `scripts/convertcarts.py` makes them from 4A cartridge dumps ; `scripts/groupcarts.py` puts them in folders by first letter (A-B, C, D ...), so the list is short.

The loader (F7) lists the `ti99_8` folder of the storage if there is one, else the top : folders first, then the cartridges by the title in each file. Enter opens a folder or loads the cartridge and resets ; `[..]` or Backspace goes up a folder. With a cartridge in, the title screen's menu has its programs after the built in ones. The menu's "Remove the cartridge" takes it out again.

Over 4A cartridges, see documents/enhancements.md : most run, 7 need the "Pac-Man fix", which is automatic.

## The storage

The board's SD card, or on the PC the directory given by `-storage` (the current directory if not). It holds the cartridges and the disk drives : DSK1-DSK4 are the folders `ti99_8/dsk1` - `ti99_8/dsk4`, files in the TIFILES format. documents/files.md shows how to use them from Extended BASIC II, through DSKn or the Hexbus directly.

Files go to and from the board over its USB-C port with `build/control` (documents/control.md), which can also put in a cartridge and start it.

## Speech

The TMS5220 speech synthesizer and its vocabulary ROMs are built in, as on the real machine : `CALL SAY` and `CALL SPGET` in Extended BASIC II, mixed with the sound.

## The p-System

The menu's "[B] FOR P-SYSTEM" starts the UCSD p-System. Its disks are images on the storage (`ti99_8/dsk1.dsk`, `dsk2.dsk`) : documents/pascal.md.

## The command line (PC)

```
build/ti99_8 [options]
```

| Option | |
| --- | --- |
| `-storage <dir>` | the directory used as the storage (the board's SD card) |
| `-cart <file>` | put in a cartridge (.ti8) |
| `-boot <letter>` | get past the title screen and choose from the menu : `a` Extended BASIC II, `b` the p-System, `c` set speed, `d` on a cartridge's programs. `-type`'s text is typed after it |
| `-cartdir <dir>` | where the loader (F7) looks : `ti99_8` on the storage if it is there, else the top |
| `-speed <percent>` | run at that speed, 10-1000 (100 is the TI-99/8's) |
| `-mute` | start with the sound off |
| `-50hz` | a TMS9129 VDP : 50 frames a second (60 is the default) |
| `-noexpansion` | no 128K expansion RAM : the 64K DRAM only |
| `-debug` | start in the CPU debugger |
| `-control` | the control link (build/control -r) on TCP port 6565 |
| `-serial` | the UART (the board's UEXT connector) on TCP port 6511 |
| `-headless` | no window or sound (for tests) |
| `-time <ms>` | close after that many milliseconds |
| `-screenshot <file>` | save the screen (BMP) when it closes |
| `-wav <file>` | record the sound to a WAV file (with `-headless`) |
| `-type <text>` | press keys, one at a time, from 3s after the start : `\n` is Enter, `\p` waits a second, `\cX` is CTRL and X |
| `-load <file>@<addr>` | a file into physical RAM (hex address, 24 bit) after the reset |
| `-state <file>` | write the CPU, the map, the screen as text and more to a file at the end (for the checks) |
| `--help` | list them |

For example, Extended BASIC II running a line typed in :

```
build/ti99_8 -storage ~/ti -boot a -type 'PRINT "HELLO"\n'
```

The board has no command line : it uses the defaults, the SD card as the storage.
