# Plan

An emulator of the TI-99/8 (TI, 1983, never sold : TMS9995 CPU at 10.738635MHz / 4, the AMIGO mapper to a 16M physical space, 64K DRAM, a TMS9118 VDP, SN76496 sound, built in speech, GROMs, the Hexbus). It runs on the Olimex ESP32-P4-PC board and on the PC (SDL3), from the same source, laid out like studio4 (/aux/claude/old/studio4), the newest of the twin emulators. The hardware is described in hardware.md.

Completed stages are in italics.

1. *Framework : the build system (PlatformIO / ESP-IDF for the board, CMake / SDL3 for the PC), the runtime, and the machine independent library parts (common, display, usb, psram, keyboard, hid, sound, storage, output), from studio4. A top level Makefile, .gitignore, LICENSE. The application is machine/apps/ti99_8. A check app (the 16 TMS9918 colours as bars, a 1kHz beep) and scripts/test.py (make test).*
2. *CPU : a TMS9995 core, written new (there is no TMS9900 family core under /aux/claude) : the full instruction set (the 9900's and MPY, DIV, DIVS, LST, LWP), BLWP / XOP / interrupts by level, cycle counts with wait states, the CRU bus. No on-chip RAM or decrementer (the MP9537, as MAME has it ; to be checked). A debugger on the framework's debugger layer (as cpu1802), with a TMS9995 disassembler. Instruction checks on the PC. Done : 179 checks pass ; on the board it runs at full speed using 25% of the time (documents/tms9995.md).*
3. ROM study : read the TI documents (mapper specification, I/O port specification, the commented source listings) and disassemble rom0.u4 and the start of rom1.u25 to settle the open questions in hardware.md : the map files, the power on map, the start up. A GPL disassembler for the GROMs. Write up what the ROMs show.
4. Memory : the logical decoder (VAQUERRO) for both modes (CRUS), the 2K SRAM, the mapper (AMIGO : 16 registers, load / save the map files, protection flags), the physical decoder (MOFETTA : DRAM, Pascal ROM, ROM1, DSR windows by CRU $1700 / $2700, cartridge space), CRU $2702 reset. The ROMs as C from ti99_8.zip.
5. TMS9901 and keyboard : the 9901 (interrupt mask and priority, P0-P15, the timer), the keyboard (14 columns x 5 rows, Alpha Lock) from the USB / SDL keyboard mapped by position and by character, the two joysticks from gamepads.
6. Video : the V9958 from old/eloise6309 (source/library/vdp), kept as a full MSX2 V9958 though the TI-99/8 uses only the TMS9918 modes. Ports mapped to the VDP's ports 0 / 1 ; its interrupt to 9901 INT2 ; the TMS9918 palette set at reset ; 60Hz (TMS9118) by default, 50Hz (TMS9129) as an option.
7. GROMs : the GROM chip (auto increment, the address read back, 6K in 8K) and the libraries : system ($9800 / $F830), $F840 / $F850 / $F860 behind PTGEN*. The VAQUERRO wait states.
8. Sound : the SN76496 (three tones, noise) as a library part, to the sound output.
9. Start up : the machine boots to the title screen and the menu, and runs Extended BASIC II. Headless checks against screenshots. 4A speed mode.
10. Cartridges : load the 4A cartridge files (.g / .c / .d, from the zips, Part 1 and Part 2 together) converted once on the PC by scripts/convertcarts.py into the suffix convention of Classic99 / FinalGROM 99 / js99er : plain files sharing a base name, the last letter saying what each is (C ROM at $6000, D its second bank, G GROM, 8 / 9 / 3 the larger bank switched ROMs). The loader lists the base names, with the title read from the cartridge's own header ; Mini Memory's RAM known by its checksum ; GROMs 3-7 on the system library, ROM at physical $FF6000, the $6000 bank switch. A loader, and -cart on the command line. Test with the cartridges listed in aistatus.md.
11. Menu and command line : F10 menu (load / remove a cartridge, reset, mute, speed, debugger, quit), F7 cartridge loader, -cart, -speed, -debug, -mute, -time, -screenshot, -wav, -load, -hold ; make test with scripts/test.py.
12. Storage : save and load BASIC programs on the SD card (the PC's -storage directory) : a Hexbus disk device, OSO and an HX5102 style drive whose files are on the storage. No cassette.
13. Speech : the TMS5220 family synthesizer and its speech ROMs (the built in speech, and text to speech through the $F840 GROMs).
14. Board : compile for the ESP32-P4-PC ; HDMI, USB keyboard and gamepads, sound, the menu and cartridges from the SD card. Checking it on the board needs the user.
15. Documents : README, the emulator's use (keys, menu, command line), the hardware as emulated, the cartridge format.
16. Pascal : the p-System (the $F850 / $F860 GROMs and the Pascal ROM), as far as the ROMs allow.

## The hardware (details in hardware.md)

| Item | As emulated |
| --- | --- |
| CPU | TMS9995, 2.68MHz machine cycles (10.738635MHz / 4). |
| Modes | 9901 P4 (CRU bit 20) : 1 TI-99/4A mode (reset), 0 native. |
| 4A mode | ROM0 $0000-$1FFF, SRAM $8000-$87FF, sound $8400, VDP $8800 / $8C00, mapper $8810, speech $9000 / $9400, GROM $9800 / $9C00, the rest mapped. |
| Native mode | All mapped except SRAM $F000-$F7FF, sound $F800, VDP $F810, speech $F820, GROMs $F830-$F86F, mapper $F870. |
| Mapper | 16 pages of 4K, each to a 24 bit physical base, with W / X / R protection. Maps loaded from / saved to the SRAM. |
| Physical | DRAM $000000-$00FFFF, Pascal ROM $F00000, DSRs $FF4000, cartridge $FF6000-$FF9FFF, ROM1 $FFA000-$FFDFFF. |
| Video | TMS9118 / TMS9129 : here the eloise6309 V9958, 16K of its VRAM used. 9901 INT2. |
| Sound | SN76496, 3.579545MHz. |
| Speech | TMS5200 family, 32K speech ROM. |
| Keyboard | 9901 P0-P3 column, INT6-INT10 rows ; columns 14 / 15 the joysticks. |

## Notes

- Code under /aux/claude is MIT and is the only code copied : studio4 (framework, the output part, menu and cartridge loader patterns), old/eloise6309 (the V9958). MAME (GPL / BSD), Ninerpedia and the TI documents are read as references only : no code is copied from them.
- The ROMs (documents/ti99_8.zip, MAME's ti99_8 set) are already here.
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

### 3. Hardware Fragmentation and Bottlenecks

- **Two Incompatible Motherboards:** The ~150 prototypes were split roughly evenly between two distinct motherboard revisions (V1 and V2). This split limits the cross-compatibility of surviving peripheral devices and complicates software/emulator preservation.
- **Dated Video Processor:** Despite jumping to a 10 MHz TMS9995 CPU and 64 KB of standard RAM, both prototype revisions retained the **TMS9118** video processor. Its feature set is virtually identical to the 99/4A's TMS9918A, meaning the TI-99/8 inherited the same graphical limitations (no 80-column text mode, limited sprites per line).
- **Hex-Bus Throughput Limitations:** The new Hex-Bus peripheral interface lacked the bandwidth to handle memory expansion, forcing users to still rely on the bulky, expensive PEB for RAM expansion up to 15 MB.

### 4. Prototype Regulatory Workarounds

- **Lead-Based RF Shielding:** Late in prototyping, TI dropped the traditional heavy metal RF shield to cut costs and used conductive **lead paint** inside the casing instead—right before lead paint was banned.

# More information on bugs and other stuff

https://www.whtech.com/ftp/#datasheets%20and%20manuals%2F99-8%20Computer
