# The TI-99/8 hardware

What has been learnt so far, from MAME (ti99_8.cpp, bus/ti99/internal/998board.cpp / .h), Ninerpedia and the ROMs in documents/reference/roms. These are references only : no code is copied. Where the sources disagree or are unsure it says so. The 1983 TI documents on WHTech / ti99.eu (the mapper specification, the I/O port specification, the commented source listings) are not yet read : they should settle the open points.

The TI-99/8 was TI's successor to the TI-99/4A, cancelled in 1983. About 150 prototypes were made, in two board revisions. It runs most 4A software in a compatibility mode, and has Extended BASIC II, a UCSD p-System (Pascal IV.12), speech (a fixed vocabulary) and the Hexbus built in.

## Overview

| Part | What it is |
| --- | --- |
| CPU | TMS9995 (the MP9537 version : no on-chip RAM and no decrementer, says MAME), crystal 10.738635MHz, so a machine cycle of 2.68MHz. A menu option slows it to 4A speed for games. |
| RAM | 64K DRAM (8 x TMS4164), physical $000000-$00FFFF. Up to 15M more on cards in the Peripheral Expansion Box. 2K SRAM (TMS4016) at a fixed logical address : the scratchpad, and the mapper's map files. |
| ROM | ROM0 8K (logical, 4A mode only), ROM1 32K (physical), the Pascal ROM 16K (physical), 30 GROMs of 6K, 32K of speech ROM. "220K of system ROMs". |
| Video | TMS9118 (60Hz, ti99_8) or TMS9129 (50Hz, ti99_8e) : a TMS9918A family VDP, 16K VRAM. |
| Sound | SN76496 family (SN94624), 3.579545MHz, write only. |
| Speech | Built in : TMS5200 family (MAME uses a CD2501ECD at 640kHz) with TMS6100 style speech ROMs cd2325a / cd2326a. |
| I/O | TMS9901 on the CRU : keyboard, joysticks, cassette, mode bits, interrupts. Hexbus (the OSO chip). Cartridge port. PEB connector. |
| Custom chips | VAQUERRO (logical decoder, wait states), AMIGO (the mapper), MOFETTA (physical decoder, GROM clock, CRU), OSO (Hexbus), POLLO (DRAM controller). HOMBRE / SKUNK are named in the WHTech schematics (roles not known yet). |

## Two modes

The 9901's P4 (CRU bit 20, "CRUS") chooses the logical decoding. Reset sets it : the machine starts in 4A mode.

### 4A (compatibility) mode, CRUS = 1

| Logical | Contents |
| --- | --- |
| $0000-$1FFF | ROM0 (8K). Reset vector : WP $83E0, PC $0D2A (seen in rom0.u4). |
| $2000-$7FFF | Through the mapper (DRAM, ROM1, cartridge...). |
| $8000-$87FF | SRAM 2K. $8000-$81FF the map files, $8300-$83FF the scratchpad (PAD), $8410 XOP 5's workspace. A write to $8400 is the sound chip's (documents/components/memory.md). |
| $8400 | Sound, write. |
| $8800 / $8802 | VDP read data / status. |
| $8810-$881E | Mapper port (even addresses, mask $FFF1). |
| $8C00 / $8C02 | VDP write data / address. |
| $9000 / $9400 | Speech read / write. |
| $9800 / $9802 | System GROM read data / address. |
| $9C00 / $9C02 | System GROM write data / address. |
| $A000-$FFFF | Through the mapper. $FFFC-$FFFF the NMI vector. |

### Native mode, CRUS = 0

| Logical | Contents |
| --- | --- |
| $0000-$EFFF | Through the mapper. ROM0 is not visible. |
| $F000-$F7FF | SRAM. $F000-$F1FF the map files. |
| $F800 | Sound, write. |
| $F810-$F81F | VDP (read data / status, write data / address). |
| $F820 | Speech (read status, write data). |
| $F830-$F83F | System GROMs. |
| $F840-$F86F | The other GROM libraries (below), when PTGEN* is on. |
| $F870-$F87E | Mapper port. |
| $F880-$FFFF | Through the mapper. $FFFC-$FFFF the NMI vector. |

### GROM libraries

Each GROM is 6K at an 8K boundary in its library's 64K. ROM files are named gM_N.bin : GROM M on the library at port N.

| Port | Library | GROMs |
| --- | --- | --- |
| $F830 ($9800 in 4A mode) | System : the OS, Extended BASIC II | 3 (0-2) |
| $F840 | p-System library 0 (MAME : "text to speech" ; see documents/reference/roms/README.md) | 8 |
| $F850 | Pascal (P8) | 8 |
| $F860 | Pascal (P3) | 3 |

$F840-$F86F answer only when PTGEN* (9901 P5, CRU bit 21) is 0 ; reset turns it off. MAME reads them at these addresses in both modes. Cartridge GROMs are on the system library, as on the 4A (GROMs 3-7).

## The mapper (AMIGO)

- The logical 64K is 16 pages of 4K. The top 4 address bits choose one of 16 map registers ; the physical address (24 bits, 16M) is the register's base plus the 12 bit offset.
- A register is 32 bits : bit 31 write protect, bit 30 execute protect, bit 29 read protect, bits 28-24 zero, bits 23-0 the base. A base of $FF0000 means unmapped (the fixed logical areas : ROM0, SRAM, devices).
- The fixed areas (ROM0 in 4A mode, SRAM, the device ports) are decoded before the mapper and do not use it.
- The map is loaded from or saved to the SRAM by a byte write to the mapper port ($8810 4A mode, $F870 native) : bits 7-4 zero, bits 3-1 the file, bit 0 = 1 load, 0 save. 8 files of 64 bytes (16 registers x 4 bytes) at SRAM base + file x $40 ($8000-$81FF / $F000-$F1FF). The CPU is held (HOLD) during the 64 byte burst. (Mapper Specifications 3.2-3.3, Armadillo Product Specifications 3.15.2 ; the sources use LMAP0 = >01, RMAP0 = >00, LMAP1 = >03, LMAP2 = >05, RMAP3 = >06.)
- A register in a file is 4 bytes : byte 0 the protect bits (bit 7 W, 6 X, 5 R, 4-0 zero), byte 1 PA23-16, bytes 2-3 PA15-0. The base is a full 24 bit value and is added to the 12 bit offset (it need not be 4K aligned, e.g. $000800).
- Reading the port gives the protection violation flags (bits 7-5 = W, X, R) and clears them. A violation would pull 9901 INT1. MAME does not do the protection : the ROM may not need it.
- The map is not set by hardware at power on : the ROM loads it. The reset code (ROM0 >0D2A) does `sbo 20`, `sbo 21`, a dummy PAS read (`movb @>2000`, Mapper Specifications 3.15), then expands the 32 byte table at ROM0 >0C0E into map file 0 at $8000 and loads it (`movb @>0D68,@>8810`, the byte >01). That map : pages 0-1 $FF0000, 2 $000800, 3 $001800, 4-7 $FF4000-$FF7000, 8-9 $FF0000, A-F $002800-$007800 (the 4A's 32K memory expansion in DRAM). It then reads each GROM base $9800-$983C.

## The physical map (MOFETTA)

| Physical | Contents |
| --- | --- |
| $000000-$00FFFF | DRAM, 64K. |
| $010000-$02FFFF | Expansion RAM, 128K (a card in the expansion box ; fitted in this emulator). The I/O port specification : the OS expects RAM to be contiguous from the on-board 64K. With it Extended BASIC II has over 170K free (Ninerpedia) and the p-System uses it for its stack and heap. |
| $F00000-$F03FFF | Pascal ROM (pascal.u25a, 16K). |
| $FF4000-$FF5FFF | The DSR space : the PEB cards, or a part of ROM1 when its CRU bit is on : CRU $2700 the internal DSR (ROM1 $4000-$5FFF), CRU $1700 the Hexbus DSR (ROM1 $6000-$7FFF). |
| $FF5FF0-$FF5FFF | OSO's registers, with CRU $1700 on. |
| $FF6000-$FF9FFF | The cartridge (16K, as the 4A's $6000-$7FFF and more). |
| $FFA000-$FFDFFF | ROM1 $0000-$3FFF. |
| $FFE000-$FFE00F | Interrupt level sense (in a comment only). |

## The CRU

| CRU | Use |
| --- | --- |
| $0000-$003E | TMS9901 (32 bits). |
| $1700-$17FE | Hexbus : OSO and the Hexbus DSR on. |
| $2700-$27FE | The internal DSR on. $2702 = 1 resets the machine. |
| others | The PEB, as on the 4A. |

The 9901 :

| Pin | Use |
| --- | --- |
| INT1 (bit 1) | The PEB's interrupt (and mapper violations). |
| INT2 (bit 2) | The VDP's interrupt. |
| INT6 | Joystick fire (columns 14, 15). |
| INT7-INT10 | Keyboard rows : ROM0's scan (INTSIM Kscan) reads 4 bits from INT7. Joysticks : up, left, right, down. |
| INT3 | The 9901's timer. |
| INT11 | Cassette in. |
| P0-P3 | Keyboard column, 0-13 ; 14 and 15 are joysticks 1 and 2. |
| P4 (bit 20) | CRUS : 1 4A mode, 0 native. |
| P5 (bit 21) | PTGEN* : 0 turns on the GROM libraries at $F840-$F86F. |
| P6 | Cassette motor. P8 audio gate. P9 cassette out. |

The July 1983 Armadillo specification (3.25.3) lists a different early layout (INT5 expansion box connected, INT6 joystick fire, four keyboard rows, INT12 an ID bit, P7 speed control) ; MAME's layout, from the real machine, is used here.

The 9901's interrupt goes to the TMS9995's INT1. Nothing else is wired to the CPU's interrupts (INT4, NMI) in MAME. The keyboard is 14 columns (P0-P3) of 4 rows (INT7-INT10), scanned by ROM0 (INTSIM's Kscan, its table Rkeytb) : column 0 is SHIFT (INT7), CTRL (INT8), FCTN (INT9), ALPHA LOCK (INT10, a plain key : the ROM toggles the lock) ; columns 1-13 hold 1qaz 2wsx 3edc 4rfv 5tgb 6yhn 7ujm 8ik, 9ol. 0p;/ =[' (the second SHIFT) -] ENTER SPACE, \` (from INT10 to INT7). Columns 14 and 15 are the joysticks.

## Timing and wait states

- VAQUERRO enforces a dead time after each GROM and VDP access : another access before it has expired holds the CPU NOT READY until it has. The Armadillo Product Specifications (3.32.4, 3.32.5) give 5.6us for GROMs (15 CLKOUT cycles) and 8us for the VDP (21.5 cycles), with no difference between VDP data and register accesses. (MAME counts 16 and 8, in its own units.) The emulator uses the specification's times.
- "4A speed" is not a hardware mode : the ROM slows itself with a delay count kept at $849E (ASSM XMLs and XOPs : "Speed control delay value. Default to >210 for approximate 99/4A speed match. Set to zero for full speed. Used as a decrementer on each VDP interrupt"). $849C is the keyboard debounce delay (default 1500 ; the reset code stores >05DC there). A 9901 bit (P7, "Speed Control Bit") is listed in the July 1983 specification but nothing found uses it.
- Reaching physical memory through the mapper takes extra cycles (MAME : READY low for three clock phases).
- The sound chip and speech also hold READY while busy.

## The Hexbus (OSO)

Registers at $FF5FF8-$FF5FFE (read : data, status, control, transmit ; write : transmit, control). A byte goes as two nibbles, low first, with HSK* and BAV* handshaking. Status bits : HSKWT, HSKRD, BAVIAS, BAVAIS, SBAV, WBUSY, RBUSY, SHSK. Control bits : WIEN, RIEN, BAVIAEN, BAVAIEN, BAVC, WEN, REN. Its interrupt is not wired in MAME. The usual peripheral is the HX5102 disk drive (the 4A's disk controllers do not work with Extended BASIC II).

## The ROM set (documents/reference/roms, MAME's ti99_8 set)

| File | Size | Where |
| --- | --- | --- |
| rom0.u4 | 8K | Logical $0000-$1FFF, 4A mode. |
| rom1.u25 | 32K | Physical $FFA000-$FFDFFF ($0000-$3FFF), DSR windows ($4000-$7FFF). Has the 4A style equates (VSBW, KSCAN, GPLLNK, DSRLNK...). |
| pascal.u25a | 16K | Physical $F00000. |
| g0-g2_f830.bin | 3 x 6K | System GROMs. |
| g0-g7_f840.bin | 8 x 6K | The p-System's GROM library 0 (not text to speech, as MAME has it). |
| g0-g7_f850.bin | 8 x 6K | Pascal (P8) GROMs. |
| g0-g2_f860.bin | 3 x 6K | Pascal (P3) GROMs. |
| cd2325a.vsm, cd2326a.vsm | 2 x 16K | Speech ROMs. |

## Software

- The OS and TI Extended BASIC II (about 60K free for programs ; more with a memory card). A start up menu like the 4A's ; a choice of 4A speed.
- UCSD p-System IV.12 (the GROMs are missing or broken on most real machines).
- Speech : CALL SAY and CALL SPGET in Extended BASIC II, from the speech ROMs' vocabulary. No text to speech is in the ROMs.
- 4A cartridges mostly work. Not 4A Extended BASIC (the built in one conflicts) ; Editor / Assembler fails its 32K check ; Terminal Emulator II only as a terminal. Ninerpedia : the V3.0 OS shows only cartridges that have at least one GROM (so ROM only cartridges, such as Atari's, may not appear).

## Cartridges available

/aux/claude/old/ti994a : about 1400 zips (Command Modules and Various), in the old split format : `.g` (GROM), `.c` (ROM bank 1), `.d` (ROM bank 2), with programs in two zips marked "Part 1 of 2" / "Part 2 of 2".

## Sources

- documents/reference/rom-source : the 99/8 system source (Extended BASIC II, its GPL, the XOP / XML support, INTSIM, the p-System secondary boot), from WHTech's "998Source Disk1-6.DSK" (source/scripts/ti99disk.py). original.zip holds the files as extracted. The folders (rom0, rom1, grom0-2 : each ROM's source ; include, other, notes) hold them reformatted by source/scripts/srcformat.py (PascalCase identifiers and comments, lower case mnemonics, ; comments aligned, the programmers' initials and dates gone) : .asm TMS9995, .gpl GPL, .txt notes and job control. source/scripts/srcrestore.py converts them back ; documents/reference/rom-source/Makefile restores them (make restore), checks the round trip (make check) and assembles the TMS9995 modules with xdt99's xas99 (make assemble). TI's GPL syntax ($IF macros, MOVE n FROM a TO b) has no assembler today. `make` in documents/reference/rom-source assembles ROM0 and ROM1 with source/scripts/as9995 (a TMS9995 assembler in C written for this source : TI's language, longer names, any case ; the files in INTSIM3's order, the addresses and ROM sizes on its command line), and `make xas99` builds them with xas99 as a second check, linked as linksim.txt does : all of it is the same as the ROMs, byte for byte : group >0000 is ROM0 >0000-1FFB, >2000 is ROM1 >0000-1FA5, >4030 is ROM1 >4030-5F85, >6000 is ROM1 >2000-3FF9. SUBPRGX (Extended BASIC's CALL of a subprogram, SUBEXIT and SUBEND ; ROM1 >335E-36C1), the one module not on the disks, is documents/reference/rom-source/rom1/subprgx.asm, disassembled from the ROM with the other modules' names (the labels and comments are not TI's). So ROM1 holds Extended BASIC II's TMS9995 code : >0000-3FFF and >4030-5FFF. notes/linksim.txt is the link : task INTSIM3, modules at >0000 (INTSIM, XOPS, ... : ROM0's XOPS is at >1036), >2000, >4030, >6000. XOPS assembles to exactly the code at ROM0 >1036.
- source/scripts/dis9995.py : a TMS9995 disassembler for the ROMs.
- documents/*.pdf : the WHTech 99/8 documents with selectable text ; the original scans and the source disk images are in documents/old.

## Open questions

- Whether the TMS9995 really has no on-chip RAM and no decrementer (the MP9537).
- The VDP : the V9938 used here starts with the MSX2 palette ; the TMS9918 colours must be set at reset.
- Exact wait states, and the speed of 4A speed mode.
- The roles of HOMBRE and SKUNK, and the interrupt level sense at $FFE000.
- The cartridge's ROM banking (the 4A's $6000 write bank switch) through the mapper.
