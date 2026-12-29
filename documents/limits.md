# Limits

- The cassette, the RS232 and other Hexbus devices, and the Peripheral Expansion Box aren't there.
- Disk images of more than 1600 sectors, or of tracks and not sectors, can't be used (`files.md`).
- Some 4A cartridges don't run, as they didn't on the real one : Extended BASIC, Editor/Assembler, and Terminal Emulator II for the most part.
- The speech has the TMS5220's pitch table, as the TMS5200's isn't known here, and its chirp is a guess.
- The CPU doesn't wait for the speech chip.
- What a program does to the VDP is seen from the next line, not in the middle of one.
- Mini Memory's RAM lasts through a reset, but isn't saved when the emulator closes.
- A cartridge's path on the storage can't be longer than 128 characters. It says so.

## Cartridges

The TI-99/8 was a prototype, and not all of the TI-99/4's cartridges work with it (the owner, 25th December 2026). School Mailer and Course Manager show their titles and then nothing, and do the same in MAME's TI-99/8. Typo II goes back to its title, or shows rubbish.
