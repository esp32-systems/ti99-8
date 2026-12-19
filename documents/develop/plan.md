# Plan

An emulator of the TI-99/8 (TI, 1983, never sold : TMS9995 CPU at 10.738635MHz / 4, the AMIGO mapper to a 16M physical space, 64K DRAM, a TMS9118 VDP, SN76496 sound, built in speech, GROMs, the Hexbus). It runs on the Olimex ESP32-P4-PC board and on the PC (SDL3), from the same source, laid out like studio4 (/aux/claude/old/studio4), the newest of the twin emulators. The hardware is described in hardware.md.

Completed stages are in italics.

1. *Framework : the build system (PlatformIO / ESP-IDF for the board, CMake / SDL3 for the PC), the runtime, and the machine independent library parts (common, display, usb, psram, keyboard, hid, sound, storage, output), from studio4. A top level Makefile, .gitignore, LICENSE. The application is machine/apps/ti99_8. A check app (the 16 TMS9918 colours as bars, a 1kHz beep) and scripts/test.py (make test).*
2. *CPU : a TMS9995 core, written new (there is no TMS9900 family core under /aux/claude) : the full instruction set (the 9900's and MPY, DIV, DIVS, LST, LWP), BLWP / XOP / interrupts by level, cycle counts with wait states, the CRU bus. No on-chip RAM or decrementer (the MP9537, as MAME has it ; to be checked). A debugger on the framework's debugger layer (as cpu1802), with a TMS9995 disassembler. Instruction checks on the PC. Done : 179 checks pass ; on the board it runs at full speed using 25% of the time (documents/tms9995.md).*
3. *ROM study : read the TI documents (mapper specification, I/O port specification, the commented source listings) and disassemble rom0.u4 and the start of rom1.u25 to settle the open questions in hardware.md : the map files, the power on map, the start up. Done 2026-12-18 : the documents converted (documents/*.pdf), the source in rom-source, scripts/dis9995.py and scripts/ti99disk.py. The GPL disassembler moves to stage 7 (the GPL source covers most of the GROMs).*
4. *Memory : the logical decoder (VAQUERRO) for both modes (CRUS), the 2K SRAM, the mapper (AMIGO : 16 registers, load / save the map files, protection flags), the physical decoder (MOFETTA : DRAM, the 128K expansion RAM at $010000-$02FFFF (always fitted ; -noexpansion to leave it out), Pascal ROM, ROM1, DSR windows by CRU $1700 / $2700, cartridge space), CRU $2702 reset. The ROMs as C from documents/roms. Done 2026-12-18 : memory.c and its checks, the start up loads the map and finds the top of memory (documents/memory.md).*
5. *TMS9901 and keyboard : the 9901 (interrupt mask and priority, P0-P15, the timer), the keyboard (14 columns x 5 rows, Alpha Lock) from the USB / SDL keyboard mapped by position and by character, the two joysticks from gamepads.*
6. *Video : the V9958 from old/eloise6309 (source/library/vdp), kept as a full MSX2 V9958 though the TI-99/8 uses only the TMS9918 modes. Ports mapped to the VDP's ports 0 / 1 ; its interrupt to 9901 INT2 ; the TMS9918 palette set at reset ; 60Hz (TMS9118) by default, 50Hz (TMS9129) as an option.*
7. *GROMs : the GROM chip (auto increment, the address read back, 6K in 8K) and the libraries : system ($9800 / $F830), $F840 / $F850 / $F860 behind PTGEN*. The VAQUERRO wait states.*
8. *Sound : the SN76496 (three tones, noise) as a library part, to the sound output.*
9. *Start up : the machine boots to the title screen and the menu, and runs Extended BASIC II. Headless checks against screenshots. 4A speed mode. Done 2026-12-18 (stages 5-9) : the title screen, the menu, Extended BASIC II runs programs typed in, CALL SOUND ; make test checks them (-type, -state's screen text, -screenshot, -wav). 4A speed is the menu's choice C, done by the ROM. On the board : full speed, 40% busy.*
10. *Cartridges : one composite file per cartridge, not compressed (the user, 2026-12-18) : scripts/convertcarts.py, run once on the PC, turns the 4A cartridge dumps (.g / .c / .d from the zips, Part 1 and Part 2 together ; or the Classic99 / FinalGROM 99 suffix files : C ROM at $6000, D its second bank, G GROM, 8 / 9 / 3 the larger bank switched ROMs) into a .ti8 file : a header (a magic word, the format's version, the title read from the cartridge's own header, flags such as Mini Memory's RAM and the bank switch type) and then blocks, each a type (GROM, ROM bank, RAM), its address or bank number and its length, then the bytes as they are. The emulator reads only this format, so it needs no zip code and the board loads a file with one read. The loader lists the .ti8 files by their titles ; GROMs 3-7 on the system library, ROM at physical $FF6000, the $6000 bank switch. A loader, and -cart on the command line. Test with the cartridges listed in aistatus.md. The format is described in documents/cartridge.md (and in stage 15's documents). Done 2026-12-18 : the test cartridges all run on the PC, Parsec and Defender on the board ; make test checks Wumpus, Defender and Mini Memory (from build/cartridges, skipped without them).*
11. *Menu and command line : F10 menu (load / remove a cartridge, reset, mute, speed, debugger, quit), F7 cartridge loader, -cart, -speed, -debug, -mute, -time, -screenshot, -wav, -load, -hold ; make test with scripts/test.py. control.py (the user, 2026-12-18) : scripts/control.py on the PC drives the emulator on the board through its USB-C serial port (or on the PC, -r, started with -control), as old/cybervision's and old/dai-computer's : their control library part (the board's server, its protocol kept) adapted, and the script copied to build/control. Files on the storage (ls, get, put, rm, mv, mkdir : the cartridges put onto the board's SD card with it), type, screen (as text), shot, sound, key, status, reset, pause, resume, regs / setreg (the TMS9995's), peek / poke (logical, and physical through the mapper), cart <file> (put a .ti8 in and reset). Its use in documents/control.md. Done 2026-12-18 on the PC : control.c (the server, in the app : it calls the machine), the runtime's -control / -serial TCP links and the board's USB-C link from old/dai-computer, KBDPressUSBKey, -load <file>@<physical address> (-hold dropped : -type and control.py's key do it) ; make test checks control.py, -load and the menu. The board part (the cartridges onto its SD card with putall) waits for the board.*
12. *Storage : save and load BASIC programs on the SD card (the PC's -storage directory) : a Hexbus disk device, OSO and an HX5102 style drive whose files are on the storage. It also takes whole disk images (the 90K / 180K .DSK sector images), which the p-System (stage 16) reads by sector. No cassette. Done 2026-12-19 : drive.c (DSK1-DSK4 as ti99_8/dsk1-4, TIFILES files ; dskN.dsk by sector), hexbus.c carrying the messages ; Extended BASIC II's SAVE / OLD, DISPLAY / INTERNAL, VARIABLE / FIXED, sequential / relative files, DELETE and the catalog (OPEN "HEXBUS.CA.101",INPUT,DISPLAY,FIXED 80) checked in make test.*
13. *Speech : the TMS5220 family synthesizer and its speech ROMs (the built in speech : Extended BASIC II's CALL SAY and CALL SPGET). There is no text to speech in this ROM set : the $F840 GROMs MAME calls text to speech are the p-System's GROM library 0 (stage 16). Done 2026-12-19 on the PC : machine/library/tms5220 (from TI's data manual), speech.c ; make test checks SAY and SPGET.*
*14. Board : compile for the ESP32-P4-PC ; HDMI, USB keyboard and gamepads, sound, the menu and cartridges from the SD card. Checking it on the board needs the user. Done 2026-12-19 : HDMI, the keyboard, a gamepad, the sound and speech (the user : it sounds the same as a real 4A's in a video), the F7 loader and its folders on the SD card, cart -f through control.py.*
*15. Documents : README, the emulator's use (keys, menu, command line), the hardware as emulated, the cartridge format. Done 2026-12-19 : README.md, documents/use.md (the keys, the menu, the storage, the command line), files.md, hardware.md, cartridge.md.*
16. Pascal : make the UCSD p-System run. Its own plan is documents/develop/ucsd.md (2026-12-19 : the built in IV.12 already reaches its command line ; the disks are the missing part). The 99/8's own is IV.12 : the Pascal ROM ($F00000), the p-code GROM libraries 0-2 ($F840 / $F850 / $F860 : TI's equate99.asm names them) and the secondary boot in rom-source ; the GROMs are said to be broken or missing on most real machines, so how far they go is to be found. The TI-99/4A's p-System (IV.0, on the p-code card) is documented and its disks survive : pascal.hansotten.com/ucsd-p-system/texas-instruments-and-ucsd/ (plain http : its https fails) has the manuals (TI's Compiler, Assembler / Linker, Editor / Filer / Utilities, Turtlegraphics, the p-code card ; the user guide, SYSMAP.TXT, Multisupport.txt ; the April 1983 UCSD p-System IV reference set from the TI Professional : Operating System Reference, Internal Architecture, Configuration...), the disk images (COMPILER, ASM-LNK, EDT-FIL, UCSD-UTI, turtle .DSK, and two 5.25" sets as .7z) and the p-code card's ROMs (TI99pcoderoms.zip). The steps : MESS ran it : the video "MESS-QMC2 - TI-99/8 P-code card built-in OS (V3.0) and Pascal 4.12" (youtube.com/watch?v=buTeBJYxYu0, the user, 2026-12-19 ; only its title read) shows the built in IV.12 working in MESS, so the ROMs and GROMs here should be enough. Also "SDD 99 Prototype running the UCSD P-System" (youtube.com/watch?v=vBTiK_QwCQo, channel endlos 99, the user, 2026-12-19 ; only its title read) : a prototype running it, on what hardware is not known from the title.
    1. Get them : the manuals to documents/pascal, typeset as the Camputers Lynx manual was (scans, OCR, proofread marked up text, typeset.py : ucsd.md step 1), the disks and ROMs to old/ (not committed if they are not freely given) ; read SYSMAP.TXT, the user guide and the Internal Architecture for the p-machine, its memory use and its disk access.
    2. The built in p-System : boot it (the menu's P-SYSTEM choice, PTGEN* on, the $F840-$F860 GROMs, the Pascal ROM), find where it stops and why (missing GROM code, its disk device), and get it to the p-System's command line if the ROMs allow.
    3. Its disks : the 4A's disk images mounted as p-System volumes (#4, #5) on stage 12's drive, by sector ; check whether IV.12 runs the IV.0 SYSTEM.EDITOR / FILER / COMPILER, or which parts it needs from them.
    4. If the built in one cannot be made to work : the 4A's p-code card as a PEB card (CRU $1F00 : its DSR ROMs at $FF4000, banked, and its own GROMs), from TI99pcoderoms.zip, run in 4A mode, as the fallback.
    5. Its GROMs as source (the user, 2026-12-19) : disassemble and comment the $F840, $F850 and $F860 GROM libraries (the p-System boot block, TMS9995 code, p-code and data) into rom-source, built with as9995 and compared with the real GROMs byte for byte in its make, as ROM0 / ROM1 and the system GROMs are.
    6. Checks : headless, edit, compile and run a small program from a disk image (screenshot and -state), in make test.
17. Windows : make the PC version build and run on Windows (the user, 2026-12-19). The runtime has a start (winsock2 in serial.c, BACKSLASH in its CMake) ; runtime.h's unistd.h / sys/stat.h, fileio's directory and file code, serial.c's poll / fcntl, and the Makefiles' shell use (and python3) are to be made to work, with MSYS2 / MinGW-w64 or Visual Studio and SDL3. control.py's serial port (COMn) and TCP link on Windows. make test run there. documents/install.md : how to install the tools and SDL3, build and run, on Linux, Windows (and macOS if it is easy), and the board (PlatformIO, the SD card, the cartridges).

## The hardware (details in hardware.md)4

| Item | As emulated |
| --- | --- |
| CPU | TMS9995, 2.68MHz machine cycles (10.738635MHz / 4). |
| Modes | 9901 P4 (CRU bit 20) : 1 TI-99/4A mode (reset), 0 native. |
| 4A mode | ROM0 $0000-$1FFF, SRAM $8000-$87FF, sound $8400, VDP $8800 / $8C00, mapper $8810, speech $9000 / $9400, GROM $9800 / $9C00, the rest mapped. |
| Native mode | All mapped except SRAM $F000-$F7FF, sound $F800, VDP $F810, speech $F820, GROMs $F830-$F86F, mapper $F870. |
| Mapper | 16 pages of 4K, each to a 24 bit physical base, with W / X / R protection. Maps loaded from / saved to the SRAM. |
| Physical | DRAM $000000-$00FFFF, 128K expansion RAM $010000-$02FFFF, Pascal ROM $F00000, DSRs $FF4000, cartridge $FF6000-$FF9FFF, ROM1 $FFA000-$FFDFFF. |
| Video | TMS9118 / TMS9129 : here a V9938 (eloise6309's V9958, reduced), 16K of its VRAM used. 9901 INT2. |
| Sound | SN76496, 3.579545MHz. |
| Speech | TMS5200 family, 32K speech ROM. |
| Keyboard | 9901 P0-P3 column, INT6-INT10 rows ; columns 14 / 15 the joysticks. |

## Notes

- Code under /aux/claude is MIT and is the only code copied : studio4 (framework, the output part, menu and cartridge loader patterns), old/eloise6309 (the V9958). MAME (GPL / BSD), Ninerpedia and the TI documents are read as references only : no code is copied from them.
- The ROMs (documents/roms, MAME's ti99_8 set) are already here.
- The design this follows (the ESP32-P4-PC / SDL3 framework) is not named in any document or source.



# Fixes

### 1. Incomplete Firmware and Software Bugs

- **Buggy Extended BASIC II:** The built-in Extended BASIC II (one of the system's biggest selling points) was never fully debugged. Surviving internal TI bug lists (such as the post-July 1983 release notes) document numerous issues and crashes inside the interpreter.
- **Missing or Broken UCSD p-System GROMs:** The TI-99/8 was designed to include built-in core support for the UCSD p-System (Pascal), stored in GROMs. Because development was cut short, most surviving prototypes either lack these GROMs entirely or ship with non-functional, incomplete versions.

### 2. TI-99/4A Backwards Compatibility Failures

Although the TI-99/8 included a slow-down mode to mimic the 99/4A's speed for games, its new OS and built-in hardware broke several flagship 99/4A cartridges and peripherals:   

- **Third-Party Cartridge Lockout:** The V3.0 Operating System expects at least one GROM chip to be present in an inserted cartridge and refuses to execute ROM-only third-party cartridges.
- **Flagship Cartridge Conflicts:**
  - The original **Extended BASIC** cartridge fails completely because it conflicts with the built-in Extended BASIC II.
  - **Editor/Assembler** crashes on startup when probing for the 32K Memory Expansion card.
  - **Terminal Emulator II** loses its non-terminal features (only basic terminal emulation works).
- **PEB Card Issues in BASIC:** While many Peripheral Expansion Box (PEB) cards physically connect and may function under Editor/Assembler, testing in emulation has shown that most PEB cards fail to work properly under the built-in Extended BASIC II.

# More information on bugs and other stuff

https://www.whtech.com/ftp/#datasheets%20and%20manuals%2F99-8%20Computer
