# AI status

**Version 1.2 is released**, and its own files were tried on Linux, Windows (Wine) and the board, where it keeps to full speed (26th December 2026).

For whoever carries on, on 25th December 2026.

- **It follows the reference design.** It was compared with the version before, byte for byte, with 252 cartridges (`../validation.md`).
- **It hasn't run on the board since.** The board is shared : don't use it unless the owner says so for that time, and follow `/aux/systems/board.md`. Compiling for it is always all right.
- **Commit at the end of each stage, and push it.** It is https://github.com/esp32-systems/ti99-8. GitHub builds each push, and makes the releases : `github.md`, which says what to check first.
- `documents/reference` isn't in git. A copy of the whole repository, as it was, is kept by the owner.
- `mem` in internal RAM is 194K, and the picture 77K. There is little left, so new tables should go in PSRAM.
- No code from other emulators is copied.

Everything below is the notes from before, a stage at a time, newest first. File names in them are the old ones : `memory.c` is now `ti8_memory.c`, and so on.

## Where things are (2026-12-18)

- plan.md : 17 stages (17 Windows, added 2026-12-19 ; 16's own plan is ucsd.md) ; stages 1-15 done (2026-12-19). documents/old (the scans, the disk images) and documents/text (the proofread sources) were deleted, and came out of the whole history on 25th December 2026 ; the marked up sources of the typeset manuals are kept in (a directory on the owner's PC) hardware.md : the hardware as learnt so far.
- documents/development/notes.md : the user's brief. documents/reference/roms : the ROMs (MAME's ti99_8 set unpacked, 27 files, listed in hardware.md).
- Sources read : MAME master, src/mame/ti/ti99_8.cpp and src/devices/bus/ti99/internal/998board.cpp / .h (read in full) ; Ninerpedia's TI-99/8 page (an overview : no maps or ports). The WHTech 99/8 documents (converted in documents/, the original scans and disk images in documents/old) and the 99/8 source disks (documents/reference/rom-source).
- Seen in the ROMs : rom0.u4's reset vector is WP $83E0, PC $0D2A (4A mode, the scratchpad workspace) ; rom1.u25 has the keyboard tables and the 4A's equate names (VSBW, KSCAN, DSRLNK...).

## Next

- The user asked for stages 10-15 (2026-12-18) : all done (2026-12-19). 16 Pascal next.
- Stage 16 in progress : see ucsd.md's Progress. Done since 6c7ccfe : the Editor by keys (CTRL C, `\cX`), its check, make upload, the GROM libraries question settled. test.py's run() timeout now grows with -time (the 90s Editor check went past 60s). Left : the Turtlegraphics port (ucsd.md : the Python assembler / linker and documents/reference/turtle are done), step 6 (the GROMs as source, parked). Step 1's manuals are done ; the Assembler / Linker manual is not wanted (the user, 2026-12-19). (a directory on the owner's PC) was found missing on 2026-12-19 (the earlier manuals' marked up sources, ocr.py) : only pascal/asm (the Assembler / Linker scans) and tessdata (tesseract's eng.traineddata, the system one is gone) are there now.

## Stages 14 and 15 (board, documents : done 2026-12-19)

- On the board : the F7 loader opens ti99_8 with [..] first ; Defender loaded through it. control.py cart -f starts Defender in 2.5s.
- Fixed : after a reset (control's RESET, F1, the menu) the GROM / VDP dead times kept the old cycle count, so the first GROM read waited as long as the machine had run (grom.c clears them). Never seen on the PC, where every check starts afresh.
- Fixed : the control link's key presses are queued (keyboard.c) ; each stays down until something has read it down, and up until read up (a second at most). The same key twice could otherwise give one press on the board.
- Speech : the user compared the board with the TI-99/4A Speech Synthesizer video (youtube.com/watch?v=n-ggVonHVno, about 8:00 : CALL SAY("HELLO"), CALL SAY("I AM #TEXAS INSTRUMENTS# HOW ARE YOU")) : it sounds the same. A word not in the vocabulary (TEXAS alone) is spelt out by XB, letter by letter.
- Documents : README.md rewritten, documents/usage.md new.
- Waiting for the board (it dropped off USB twice, 2026-12-18 : no /dev/ttyACM0) : upload (bootcart.h removed : the F7 loader and the SD card now), then source/scripts/control.py putall build/cartridges ti99_8, then check F7 loads one.

## Stage 13 (speech, done on the PC 2026-12-19)

- source/shared/parts/tms5220 : the synthesizer, new, from TI's TMS 5220 data manual (WHTech "Datasheets - TI" : TMS5220.PDF, its page 27 coding table ; the TMS5220C and TMS6100 manuals). Commands, status, the FIFO, LPC frames at 8kHz through the lattice filter. Run from the machine's loop (speech.c : a share of the samples each scan line), buffered, mixed with the SN76496 in video.c.
- Bit order (worked out, and consistent with SPGET's bit reversal in gsub2.gpl) : the .vsm files hold each byte as read serially, bit 0 first ; fields are made first bit highest ; Read Byte gives the CPU the byte reversed. The FIFO's bytes are read bit 0 first too.
- Not known, so approximated : the TMS5200's own pitch table (the TMS5220's used) and the chip's chirp (made up). Speech sounds right in length ; how close it sounds is for the user to judge. READY is not held while the chip is busy.
- The $F840 GROMs are not text to speech (MAME's label) but the p-System's GROM library 0 (TI's equate99.asm ; the boot block the menu reads) : renamed gromP0 / GROM_P0 ; the user folded the old stage 14 (disassemble them) into the Pascal stage (now 16), with $F850 / $F860.
- the old makeroms.py makes the speech ROM's C array too.
- make test : 3 speech checks (SAY and SPGET / SAY, 25 frames each ; HELLO heard in -wav). Uploaded to the board (2026-12-19) for the user to listen to.

## Stage 12 (storage, done 2026-12-19)

- hexbus.c : OSO a byte at a time ; a message (device, command, LUN, record, buffer length, data length, data) goes to drive.c when complete, its reply (length, data, status) read back while REN is on. drive.c : devices 100-104 (100 is DSK1), the DSR's commands (documents/reference/rom-source/rom1/hexbus.asm), whole files held in memory while open and written back as TIFILES on close or reset.
- The catalog : OPEN #1:"HEXBUS.CA.101",INPUT,DISPLAY,FIXED 80 (the DSR opens it itself : other attributes give error 130) ; each LINPUT is command >0E with the record number counted by the DSR, record n being file n. At the end, error 130 (ON ERROR).
- make test : 7 storage checks, typed into Extended BASIC II at -speed 1000. The board build compiles (not run there).
- Also in this stage : the cartridge loader opens folders (source/scripts/groupcarts.py makes them), control.py lists in pages and putall copies subdirectories, the debugger's CY, the Pac-Man fix (7 of the 268 cartridges trigger it), the VDP reduced to a V9938 (user, 2026-12-19).

## Stage 11 (menu, command line, control.py : done on the PC 2026-12-18)

- source/components/ti99_8/src/ti8_control.c : the control server (old/dai-computer's protocol ; TI99CONTROL 1), CTLUpdate() each time round the main loop ; PAUSE stops the machine as the menu does. source/scripts/control.py (copied to source/scripts/control.py) ; documents/components/control.md.
- Taken from old/dai-computer : the runtime's serial.c (-control TCP 6565, -serial TCP 6511 for the UART), the board's COMSerial* on the USB-C port with COMSetLogging (the UART functions renamed COMUart*), keyboard.c's KBDPressUSBKey (KBDIsKeyDown sees it too : the 9901 reads the main keys by character), and the runtime's file.c / directory.c / filedirect.c (FSRename ; fseek, fclose, closedir and mkdir no longer report a stale errno : WRITE / READ failed with -2 before).
- -load <file>@<physical address> (RAM). -hold dropped : -type and control.py's key cover it.
- make test : 36 checks, all pass (control : put, get, ls, key, screen, type, poke / peek, regs, menu F10 / Esc, shot, cart, eject ; -load).

## Stage 10 (cartridges, done 2026-12-18)

- source/scripts/convertcarts.py (268 .ti8 from old/ti994a, build/cartridges), cartridge.c (CARTLoad, CARTLoadImage), menu.c (F10 menu, F7 loader), -cart / -cartdir / -speed / -mute. Tested on the PC (2026-12-18) : Wumpus, TI Invaders, Munch-Man, Tombstone City, Car Wars, Parsec, Alpiner, Defender, Mini Memory (Easy Bug writes and reads >7000), TE II (set up screen), Editor / Assembler (its menu ; its 32K check not tried yet) all start. Parsec and Defender (bank switched) run on the board (the user played them, gamepad fire) via bootcart.h : a .ti8 as a C array, gitignored, loaded when argc is 0 (the board has no command line) ; remove it to use the F7 loader. Left for stage 11 : the cartridges onto the board's SD card (control.py), the F7 loader on the board. make test : 5 cartridge checks (Wumpus menu and play, Defender listed and plays, Mini Memory RAM).

## Stages 5-9 (done 2026-12-18 : the 9901, keyboard, VDP, GROMs, sound, start up)

- machine/apps/ti99_8 : tms9901.c (the 9901 : interrupts, timer, ports ; the keyboard matrix from the PC's keys by position, the arrows / backspace / escape / delete / insert as FCTN keys, CAPS LOCK as ALPHA LOCK ; gamepads as joysticks), grom.c (the four libraries ; VAQUERRO's dead times, GROM 15 and VDP 22 cycles), video.c (the VDP ports, the picture doubled to 640 x 480, the TMS9918 colours, the SN76496 as the sound source, the frame : 262 lines, 313 with -50hz), hexbus.c (OSO with nothing on the bus : a write is taken at once, nothing answers ; without it the ROM waits for HSKWT for ever). main.c runs a line (171 cycles) at a time.
- Library parts : vdp (old/eloise6309's V9958 reduced to a V9938 (2026-12-19), VRAM in PSRAM on the board when internal RAM has no 128K left : it has not), sn76496 (new).
- -type <text> (\\n ENTER, \\p a second) presses keys by position ; -state adds the VDP registers, the screen as text (ROWnn), the GROM addresses, the sound registers, the last 64 PCs (TRACE).
- make test : title, menu, Extended BASIC II (193529 bytes free with the expansion RAM) running a typed program, CALL SOUND at 440Hz : all pass. The TMS9995 checks are assembled with as9995 (no asl needed, 2026-12-18).
- On the board : full speed, 40% busy, could reach 6.5 MHz. The user saw it boot and beep normally on HDMI (2026-12-18).
- The keyboard scan in the ROM reads only INT7-INT10 for keys (hardware.md had 5 rows) ; INT6 is the joystick fire.

## Stage 4 (memory, done 2026-12-18)

- machine/apps/ti99_8 : machine.h, memory.c (documents/components/memory.md), roms.c (source/scripts/makeroms.py : ROM0, ROM1, the Pascal ROM ; the GROMs and speech ROMs come with their stages). main.c runs ROM0 through it ; -noexpansion, -state <file> (the CPU, the map and the SRAM at the end, for the checks).
- test/ : 73 checks of the decoders, the mapper, protection, CRU $2702, and the page table against the decoders ; make test also checks the start up (map file 0, XOP 4,5's top of memory $030000 / $010000).
- MAME's 998board.cpp is in (a directory on the owner's PC) (the user, 2026-12-18). Settled from it and the mapper's decode equation : the 4A mode SRAM is $8000-$87FF (XOP 5's workspace is $8410), sound decoded first.
- Speed on the board : full speed, 34% busy, could reach 7.75 MHz (documents/components/memory.md).
- The VAQUERRO dead times (GROM 5.6us, VDP 8us) are left to stages 6 and 7.
- After the reinstall : asl / p2bin (Macroassembler AS) are not installed, so the TMS9995 checks (source/shared/parts/tms9995/test) cannot run ; and the emulator's CMake cache named /usr/bin/gmake (gone) : source/components/ti99_8/src/ti8_build/emulator was deleted to make it again.

## Stage 3 (ROM study, done 2026-12-18)

- The WHTech documents converted to text PDFs (now documents/old/ocr) with the earlier documents' method (deskew, tesseract hOCR, ReportLab rebuild), plus a 2x upscale and blur before the OCR for these 200dpi bilevel scans. The schematic and the Vaquerro diagrams kept as images with hidden text (documents/old/ocr ; the untouched scans in documents/old). The script lives in the scratchpad (rebuild.py) : it is not part of the project.
- The 99/8 source (6 PC99 track dump disks) extracted with source/scripts/ti99disk.py to documents/reference/rom-source. XOPS matches ROM0 >1036 exactly. The ROMs could be rebuilt only in part : the 9995 sources would assemble with a TI syntax assembler (xdt99), but the reset / interrupt code, most of ROM1, the Pascal and speech ROMs are not in the source, and the GPL uses TI's structured macro GPL assembler, which no current tool supports.
- The system source rebuilt (documents/reference/rom-source, make) : the 23 TMS9995 modules assemble with xas99 and link (source/scripts/xas99link.py) to the same bytes as ROM0 and ROM1 >0000-5FFF. SUBPRGX (ROM1 >335E-36C1), not on the disks, was disassembled into documents/reference/rom-source/rom1/subprgx.asm (user, 2026-12-18). Fixes for xas99 : the @ TI's assembler did not need, its built in names (VDPRD...) renamed in modules that REF / DEF them, odd length modules padded to a word (as TI's task builder), a REF at a module's address 0 put in after linking (the object format cannot chain it).
- source/scripts/as9995 (user, 2026-12-18) : a TMS9900 / TMS9995 assembler in C. TI's assembler language with longer names and any case (the user's only changes) ; like 64tass, a list of files assembled in order, no linker : -o output, -f fill size, -c CRC block, -a address=offset on the command line. Assembles the reformatted source directly : documents/reference/rom-source `make` builds ROM0 / ROM1 with it, the same byte for byte. Binary to build/as9995.
- as9995 also assembles GPL (.gpl files, TI's GPL assembler language : $IF / $ELSE / $SELSE / $END, $WHILE, $REPEAT / $UNTIL, MOVE, FMT, ?COPY). documents/reference/rom-source `make` builds the system GROMs 0-2 from grom0-2, the same as g0-g2_f830.bin byte for byte (2026-12-18). Learnt from the ROM : a test against 0 is CZ ; .bitN is bit n from the LSB ; .le. is CGT (signed), negative ; FEND's address is the byte after FOR ; a byte immediate is its low byte (no range error) ; POP d is ST *>7C,d ; CHECKSUM makes nothing ; bare CB / YPT / XPT are >7D-7F.
- Every 8K ROM page (ROM0, ROM1's four) and every GROM (all 22 in documents/reference/roms) ends with a CRC-16/CCITT (poly >1021, from >FFFF, MSB first, stored high byte first) of the rest of it. With it (as9995 -c), ROM0 and ROM1 are rebuilt whole. The Hexbus DSR page (ROM1 >6000-7FFF) is documents/reference/rom-source/rom1/hexbus.asm (2026-12-18) : from TI's listing (WHTech's TI 99-8 Hexbus DSR Source PDF, in git history at documents/old), OCR'd (its text layer plus RapidOCR, pip, in the scratchpad venv ; no tesseract here), code fixed until byte for byte ; comments not proofread.
- fmex.gpl's C$WRITE corrected to C$WRIT (TI's assembler cut names to 6 characters) : source/scripts/srcformat.py CORRECTIONS, so make check / --tree keep it.
- Settled : the mapper's command byte and file format, the power on map (ROM0 >0C0E), the start up (dummy PAS read, map file 0, GROM base reads, xop 4,5 INITM, the GPL interpreter), the dead times, "4A speed" being software ($849E).

## Stage 2 (CPU, done 2026-12-18)

- source/shared/parts/tms9995 : the core (include/cpu_execute.h, included by the app with its memory / CRU macros), src/tms9995.c (state, interrupt lines), debugger/ (from studio4's cpu1802 debugger : breakpoints are addresses the CPU checks, tms9995.breakA / B, not patched opcodes ; new disassembler and register screen), test/ (harness.c + tests.py : asl programs, 179 checks, all pass ; in make test).
- Written from the TMS9995 Data Manual : documents/reference/manuals/tms9995.pdf (WHTech, a scan ; OCR'd with tesseract, the timing tables read as images). documents/tms9995.md : what is emulated and how.
- No on-chip RAM, no decrementer (the MP9537, as MAME has it). Automatic first wait state on (one per byte access) : the 99/8 starts with READY low. The machine can add waits (tms9995.waitCycles) : for the VAQUERRO GROM / VDP waits and the mapper later.
- The app (source/components/ti99_8/src/ti8_main.c) : the colour bars, the beep, and a benchmark loop in 64K of RAM at the real speed, logging the speed every 5s. CPU_DEBUGGER = 1.
- Speed (the user asked) : on the board 2685 kHz, 25% busy, could reach 10.4 MHz (3.9 x) ; on the PC 17% busy, 15 MHz. Read from the board's log on /dev/ttyACM0 (115200) after make upload.
- runtime/source/common.c : COMClockMicroseconds added (the board had it, the runtime did not).
- studio4 has moved to (a directory on the owner's PC) (the user moved it).

## Stage 1 (framework, done 2026-12-18)

- Copied from (a directory on the owner's PC) (now (a directory on the owner's PC)) : machine/environment (without managed_components, dependencies.lock, sdkconfig.p4 : made by the build), machine/runtime, the library parts common display usb psram keyboard hid output sound storage, CMakeLists.txt, idf_component.yml, linker.lf ; the top Makefile, .gitignore, LICENSE.
- Renamed : library/include/ti99_8.h (was studio4.h), ti99_download in environment/download.cmake, the window title "TI-99/8". CPU_PART is tms9995 in library/ and runtime/CMakeLists.txt (written in stage 2 ; CPU_DEBUGGER = 1 since then). LIBRARY_PARTS / RUNTIME_PARTS : add machine parts as they are written.
- machine/apps/ti99_8 : main.c is a check app (the 16 TMS9918 colours as bars, the bottom quarter reversed ; a 1kHz beep for 0.5s). The TMS9918 palette there ($0RGB) is the one to use for the VDP.
- make test : source/tests/runtests.py, 6 checks, all pass (bars, beep frequency and length, from -screenshot / -wav headless).
- make compile for the board succeeds (RAM 9.5%, flash 9.7%). Not run on the board.

## Decisions made

- Twin design as studio4 : one source for the Olimex ESP32-P4-PC board and the PC (SDL3). (notes.md)
- The VDP is old/eloise6309's V9958, kept to the full MSX2 standard even though the machine only uses the MSX1 (TMS9918) modes. (notes.md) Reduced to a V9938 (user, 2026-12-19) : no horizontal scroll (R#25-R#27), no YJK modes, ID 0 in S#1, commands only in G4-G7.
- MAME, Ninerpedia and the TI documents are references only : no code copied. (notes.md)
- 128K expansion RAM in the design (user, 2026-12-18) : physical $010000-$02FFFF, contiguous with the 64K DRAM as the OS expects (I/O Port Specifications 3.2). Fitted by default.
- 60Hz (ti99_8, TMS9118) is the default ; 50Hz an option. (user, 2026-12-18)
- Storage : the SD card (a Hexbus disk drive on the storage : stage 12). No cassette needed. (user, 2026-12-18)
- Cartridges (user, 2026-12-18) : the suffix convention (Classic99, FinalGROM 99, js99er), not a format of our own : nameC.bin (ROM $6000), nameD.bin (second bank), nameG.bin (GROM), name8.bin / 9 / 3 (larger banked ROMs). source/scripts/convertcarts.py makes them once from the TOSEC style zips in old/ti994a (Part 1 / Part 2 joined). The loader shows the title from the cartridge's header. Considered and not chosen : .rpk (MAME : zip + layout.xml, needs unzip and XML on the board), a .t8c of our own.
- Test cartridges (advised by Claude, user agreed, 2026-12-18), from old/ti994a/Command Modules :
  - Hunt The Wumpus : GROM only, the simplest.
  - TI Invaders, Munchman, Tombstone City, Car Wars : GROM and ROM games.
  - Parsec, Alpiner : speech as well (stage 13).
  - Mini Memory : GROM, ROM and its RAM at $7000.
  - Defender (Atari) : ROM only, banked. The 3.0 OS does list it : monitor.gpl reads ROM >6000, a header >AA with a negative version byte is listed (the "GROM only" rule was wrong).
  - Terminal Emulator II : speech, only works in part on a real 99/8.
  - Editor / Assembler : known to fail its 32K check on a real 99/8 : should fail the same way.

## Sources

- MAME : github.com/mamedev/mame, src/mame/ti/ti99_8.cpp, src/devices/bus/ti99/internal/998board.cpp / .h.
- Ninerpedia : ninerpedia.org/wiki/TI-99/8.
- WHTech (ftp.whtech.com, "datasheets and manuals/99-8 Computer" and source/998Source Disk1-6.DSK) : the 1983 TI documents and the system source (read ; originals in documents/old). Proofread text in documents/text/NAME.txt, typeset by source/scripts/typeset.py to documents/reference/manuals/NAME.pdf ; the earlier cleaned copies of those scans are in documents/old/ocr. typeset.py needs reportlab (not installed system wide : a venv) and finds the Liberation / DejaVu fonts under either the Debian or the Arch paths.
- documents/text/appendices.txt : the 99/8 Appendices (TI Extended BASIC II, Appendices A-W and the Glossary, final draft 15 September 1983), done 2026-12-18. The scan lacks book pages 47 (Appendix Q), 54-55 (Appendices T and U : I/O error messages) and 58 (part of Appendix W) ; pages 46 and 57 are scanned twice. Noted in the text where they fall.
- (a directory on the owner's PC) : the framework and the debugger.
- documents/reference/manuals/tms9995.pdf : the TMS9995 Data Manual (ftp.whtech.com, Datasheets - TI/TMS9995.pdf). documents/reference/manuals/tms9995.pdf : it typeset (source/scripts/typeset.py, A4) : text and Tables 1-11 proofread against the scan and set again, the drawings cropped from the scan. The source and drawings are kept out of the repository, in (a directory on the owner's PC) (a directory on the owner's PC) : the V9958 (source/library/vdp, documents/library/vdp.md).
