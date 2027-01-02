# Changes

Newest first.

## 2nd January 2027 : version 1.7

- **`MOV R0,*R0+` and its like store the register as it was**, not after it has been increased : the same for every instruction that reads a register and then uses it with `*R+`. It was found by MDEX, on the Powertran Cortex, which has the same TMS9995.

## 1st January 2027 : version 1.6

- **Ctrl-F11 opens the menu**, and closes it. It was Print Screen, which Windows and Linux use for a picture of the screen. Print Screen is now an ordinary key.
- **The Windows and Linux downloads have `control.py`**, which works the emulator from a script or the command line. It needs Python 3. `control.md` has its commands.
- `install.md` explains the launcher, which keeps several emulators on the board.

## 1st January 2027 : version 1.5

- **On the SD card, everything but the ROMs is in `/software/ti99-8`**, which was `/ti99-8`. Move yours, or it won't find them. That is the games, the disks, and the settings. The ROMs stay in `/systems/roms/ti99-8`.
- **The function keys are the computer's own again** : of those that controlled the emulator only Ctrl-F12 (turbo) is left, and the rest is in the menu (Print Screen).
- **On the PC, a file is started by its name by itself**, as the last thing on the line. `-start` is for one on the storage. `usage.md` has them.
- The parts that the emulators have in common are in one place, https://github.com/esp32-systems/components, as `source/shared`. Nothing is different to use. A `git clone` needs `--recurse-submodules`, or the first `make` fetches it.

## 29th December 2026 : version 1.4

- **On the SD card, the ROMs go in `/systems/roms/ti99-8`**, which were in `/roms`. **Everything else is in `/ti99-8`**, which was `/ti99_8`. Move yours, or it won't find them.
- **`convertcarts.py` makes five cartridges properly** : Demon Attack, Hopper, Sneggit, Computer Math Games I and Early Logo Learning Fun. Their dumps have a ROM named as a GROM, or a GROM as a ROM. Make them again : it is in `documents/components/cartridge.md`.
- **A quick tap of Scroll Lock always stops it for the debugger**, and quick taps of the debugger's own keys work too. One that was let go before the debugger looked was missed.
- **Writing one of the video chip's registers moves its memory address too**, as the real one has one place for both.
- **The video chip's memory address stays in its 16K in the undefined screen modes too.** An MSX game had a blank screen because of it. Nothing for the TI is known to need it.
- **Turtlegraphics can be used from Pascal** : how is in `documents/pascal.md`. The emulator hasn't changed for it. The unit isn't in the repository, as it is someone else's.
- **The lists of files show everything.** What can't be used here is grey, after the rest.

## 28th December 2026 : version 1.3

- **Shift-Pause goes to the launcher's menu**, and so does Ctrl-Alt-AltGr with Shift, on a board that has the launcher.
- **The debugger shows memory as separate bytes**, not run together.
- **`control.py` is the same in every one of these emulators.** What is only for this one is in `machine.py`, beside it. All the commands are in `documents/control.md`. Some have changed : `cart -` takes the cartridge out, `run` takes its frames in decimal. It can `try` a file from the PC, and `shot` takes PNG or PPM.
- **The debugger's keys are the same in every one of these emulators.** Up and Down move its memory, and Escape runs it. They are all in `documents/usage.md`.
- **The debugger's cycles are those since the frame began**, in decimal.

## 26th December 2026 : version 1.2

- **A TI-99/4A's disk image can be a drive in BASIC.** Copy it to the storage as `ti99_8/dsk1.dsk`, and its files can be opened, loaded, saved, deleted and listed (`../files.md`). It was only for the p-System.
- `control.py roms` leaves out directories.

## 26th December 2026 : version 1.1

- **The board's green LED flashes while something loads.**
- **The arrows, Backspace, Escape, Delete, Insert, and Shift with a key, never give the plain letter.** The TI's ROM could see the key before FCTN or SHIFT.
- **The menu doesn't flash** as the selection moves : only the rows that changed are drawn.
- **In a list of files, a letter goes to the first name that starts with it**, and again to the next.

## 25th December 2026 : version 1.0

- **Version 1.0 is released.**

## 25th December 2026

- It follows the reference design : the layout, the shared parts, the menu, settings and documents.
- **The ROMs aren't built in.** They are files in `/roms/ti99_8` on the SD card (`../roms.md`).
- **Print Screen, or F12, is the menu**, and it has the cartridges. They were on F10 and F7. Scroll Lock is the debugger, which was F6.
- The display is 1280 x 720, and the picture 960 x 720. It was 640 x 480.
- **Connect Four, Hangman and Yahtzee have pictures.** They write to VDP registers above 7, which a TMS9118 takes as the first 8. They were taken as the V9938's own.
- The VDP has 16K, not 128K, and transparent sprites collide, as on a TMS9118.
- Sprites are looked at in every frame, even one that isn't drawn.
- Speeds are in times, not percent. The sound isn't turned off from the menu any more.
- Options : `-frames` for `-time`, `-sound` for `-wav`, `-ram` for `-load`, which is now a cartridge. `-screenshot` is a PPM. `-cartdir` and `-mute` have gone.
- `control.py` : `play`, `run`, `menu`, `bench`, `cores` and `roms` are new. `cart` alone takes the cartridge out, which was `eject`, and `cart -f` is `play`, then `boot d`. Its `sound` has gone.

## 19th December 2026

- The first version, with cartridges, disks, speech and the p-System, on the board and the PC.
