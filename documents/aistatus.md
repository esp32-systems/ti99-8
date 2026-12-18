# AI Status

Notes for picking the work up later.

## Where things are (2026-12-18)

- plan.md : 16 stages ; stages 1-2 done (2026-12-18). A local git repository (no remote : the user said not to worry about a repository yet). hardware.md : the hardware as learnt so far.
- documents/notes.md : the user's brief. documents/ti99_8.zip : the ROMs (MAME's ti99_8 set, 27 files, listed in hardware.md).
- Sources read : MAME master, src/mame/ti/ti99_8.cpp and src/devices/bus/ti99/internal/998board.cpp / .h (read in full) ; Ninerpedia's TI-99/8 page (an overview : no maps or ports). Not yet read : the TI documents on WHTech / ti99.eu (mapper specification, I/O port specification, the commented OS / Hexbus DSR / GPL interpreter listings, memory map files).
- Seen in the ROMs : rom0.u4's reset vector is WP $83E0, PC $0D2A (4A mode, the scratchpad workspace) ; rom1.u25 has the keyboard tables and the 4A's equate names (VSBW, KSCAN, DSRLNK...).

## Next

- Stage 3 : read the TI documents (WHTech / ti99.eu) and disassemble rom0.u4 / rom1.u25 to settle hardware.md's open questions. The commented 99/8 source listings would help most.
- Stage 3 before stage 4 : the open questions in hardware.md (the map files, the power on map) decide how the mapper is written.

## Stage 2 (CPU, done 2026-12-18)

- machine/library/tms9995 : the core (include/cpu_execute.h, included by the app with its memory / CRU macros), src/tms9995.c (state, interrupt lines), debugger/ (from studio4's cpu1802 debugger : breakpoints are addresses the CPU checks, tms9995.breakA / B, not patched opcodes ; new disassembler and register screen), test/ (harness.c + tests.py : asl programs, 179 checks, all pass ; in make test).
- Written from the TMS9995 Data Manual : documents/tms9995.pdf (WHTech, a scan ; OCR'd with tesseract, the timing tables read as images). documents/tms9995.md : what is emulated and how.
- No on-chip RAM, no decrementer (the MP9537, as MAME has it). Automatic first wait state on (one per byte access) : the 99/8 starts with READY low. The machine can add waits (tms9995.waitCycles) : for the VAQUERRO GROM / VDP waits and the mapper later.
- The app (machine/apps/ti99_8/main.c) : the colour bars, the beep, and a benchmark loop in 64K of RAM at the real speed, logging the speed every 5s. CPU_DEBUGGER = 1.
- Speed (the user asked) : on the board 2685 kHz, 25% busy, could reach 10.4 MHz (3.9 x) ; on the PC 17% busy, 15 MHz. Read from the board's log on /dev/ttyACM0 (115200) after make upload.
- runtime/source/common.c : COMClockMicroseconds added (the board had it, the runtime did not).
- studio4 has moved to /aux/claude/old/studio4 (the user moved it).

## Stage 1 (framework, done 2026-12-18)

- Copied from /aux/claude/studio4 (now /aux/claude/old/studio4) : machine/environment (without managed_components, dependencies.lock, sdkconfig.p4 : made by the build), machine/runtime, the library parts common display usb psram keyboard hid output sound storage, CMakeLists.txt, idf_component.yml, linker.lf ; the top Makefile, .gitignore, LICENSE.
- Renamed : library/include/ti99_8.h (was studio4.h), ti99_download in environment/download.cmake, the window title "TI-99/8". CPU_PART is tms9995 in library/ and runtime/CMakeLists.txt (written in stage 2 ; CPU_DEBUGGER = 1 since then). LIBRARY_PARTS / RUNTIME_PARTS : add machine parts as they are written.
- machine/apps/ti99_8 : main.c is a check app (the 16 TMS9918 colours as bars, the bottom quarter reversed ; a 1kHz beep for 0.5s). The TMS9918 palette there ($0RGB) is the one to use for the VDP.
- make test : scripts/test.py, 6 checks, all pass (bars, beep frequency and length, from -screenshot / -wav headless).
- make compile for the board succeeds (RAM 9.5%, flash 9.7%). Not run on the board.

## Decisions made

- Twin design as studio4 : one source for the Olimex ESP32-P4-PC board and the PC (SDL3). (notes.md)
- The VDP is old/eloise6309's V9958, kept to the full MSX2 standard even though the machine only uses the MSX1 (TMS9918) modes. (notes.md)
- MAME, Ninerpedia and the TI documents are references only : no code copied. (notes.md)
- 60Hz (ti99_8, TMS9118) is the default ; 50Hz an option. (user, 2026-12-18)
- Storage : the SD card (a Hexbus disk drive on the storage : stage 12). No cassette needed. (user, 2026-12-18)
- Cartridges (user, 2026-12-18) : the suffix convention (Classic99, FinalGROM 99, js99er), not a format of our own : nameC.bin (ROM $6000), nameD.bin (second bank), nameG.bin (GROM), name8.bin / 9 / 3 (larger banked ROMs). scripts/convertcarts.py makes them once from the TOSEC style zips in old/ti994a (Part 1 / Part 2 joined). The loader shows the title from the cartridge's header. Considered and not chosen : .rpk (MAME : zip + layout.xml, needs unzip and XML on the board), a .t8c of our own.
- Test cartridges (advised by Claude, user agreed, 2026-12-18), from old/ti994a/Command Modules :
  - Hunt The Wumpus : GROM only, the simplest.
  - TI Invaders, Munchman, Tombstone City, Car Wars : GROM and ROM games.
  - Parsec, Alpiner : speech as well (stage 13).
  - Mini Memory : GROM, ROM and its RAM at $7000.
  - Defender (Atari) : ROM only, banked : checks the V3.0 OS rule (only cartridges with a GROM are shown).
  - Terminal Emulator II : speech, only works in part on a real 99/8.
  - Editor / Assembler : known to fail its 32K check on a real 99/8 : should fail the same way.

## Sources

- MAME : github.com/mamedev/mame, src/mame/ti/ti99_8.cpp, src/devices/bus/ti99/internal/998board.cpp / .h.
- Ninerpedia : ninerpedia.org/wiki/TI-99/8.
- WHTech (ftp.whtech.com) and ti99.eu : the 1983 TI documents (not yet read).
- /aux/claude/old/studio4 : the framework and the debugger.
- documents/tms9995.pdf : the TMS9995 Data Manual (ftp.whtech.com, Datasheets - TI/TMS9995.pdf). /aux/claude/old/eloise6309 : the V9958 (source/library/vdp, documents/library/vdp.md).
