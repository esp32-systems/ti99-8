# Stage 16 : the UCSD p-System

The plan for stage 16 (documents/development/plans.md). The TI-99/8 has a UCSD p-System, version IV.12, built in : the menu's "[B] FOR P-SYSTEM". The aim is to run it as far as the ROMs allow, with its disks on the SD card, and to have TI's GROM code for it as source.

## What it is made of

| Part | Where | |
| --- | --- | --- |
| The Pascal ROM | physical $F00000-$F03FFF | pascal.u25a, 16K |
| p-code GROM library 0 | $F840 | g0-g7_f840.bin, 8 GROMs. g0 starts with the boot block the menu reads |
| p-code GROM library 1 | $F850 | g0-g7_f850.bin, 8 GROMs |
| p-code GROM library 2 | $F860 | g0-g2_f860.bin, 3 GROMs |
| PTGEN* | 9901 P5 (CRU bit 21) | 0 turns the three libraries on ; reset turns them off |
| The secondary boot | documents/reference/rom-source/other/sboot.asm | "Disk Based Version, Temporary Version, March 8, 1983". Loaded into the SRAM by the primary boot in the console ROM, runs in 4A mode, reads sectors through a disk DSR (>34A-354 : sector, drive, read / write, VDP buffer), and sets the mapper files and the Pascal memory fence (>41C, >420) |
| The menu's side | documents/reference/rom-source/grom0/monitor.gpl | Bootbl (>1B0) : 768 bytes read for the p-System boot. Tag >AAAA is the p-System itself, >FFFF p-System applications ; bytes 8-9 the entry point, 10 the name's length, 11 on the name ("P-SYSTEM") |

TI's equate99.asm puts the libraries' data ports at >F840, >F880 and >F8C0 (address ports +2). The emulator follows MAME, $F840 / $F850 / $F860. Which is right for these ROMs is to be settled.

## Where it is now (2026-12-19)

Before any work on this stage, the built in p-System already starts on the emulator. "[B] FOR P-SYSTEM" gives :

```
Command: E(dit, R(un, F(ile,? [IV.12 B]
Command: G(o, S(et date,? [IV.12 B]          (after ?)
```

- **S(et date :** works : "Today is September 13, 1983", and asks for the correct date.
- **G(o :** TI's "SPECIAL p-SYSTEM COMMANDS" menu : A. Run a program, B. Copy a disk, C. Copy a file, D. Delete a file, E. List the files on a disk, F. Format a new disk, G. Clear a disk directory ...
- **E. List the files on a disk :** asks "Which volume?", offering what looks like RAMDISK. With COMPILER.DSK as ti99_8/dsk1.dsk, both 4 and #4 give "Volume not found. Please Reenter." So it doesn't reach the disks yet.
- **E(dit, R(un, F(ile :** not tried yet. They need SYSTEM.EDITOR, SYSTEM.FILER and so on from a disk.

So the p-machine, the ROM and the GROMs work. The missing part is the disks.

## Progress (2026-12-19, later)

- **Step 1 (documents) : started.** The P-Code Card manual is typeset (documents/reference/pascal/P-Code Card.pdf, its source in (a directory on the owner's PC)). The Editor, Filer and Utilities manuals are typeset (documents/reference/pascal/Editor.pdf, Filer.pdf, Utilities.pdf). The typesetter's fonts moved in the reinstall : a copy with the Arch paths (/usr/share/fonts/liberation, TTF/DejaVuSans.ttf) is kept with ocr.py in (a directory on the owner's PC) (run with a venv that has reportlab ; RapidOCR for ocr.py) ; eloise's own was not changed. The Compiler manual is typeset (documents/reference/pascal/Compiler.pdf). Turtlegraphics.pdf (a third-party unit for the 4A ; its disk does not run on the 99/8 : see the Turtlegraphics disk below) and the 4A p-System Guide.pdf are there too. The Assembler / Linker manual : not wanted (the user, 2026-12-19 : "don't bother with the assembler reference"). Its scans are in (a directory on the owner's PC), not typeset.
- **Steps 2-4 : done for the main case.** The p-System reads the disks through the Hexbus. Hexbus command $12 reads sectors (data : the first sector, the count, two bytes each, low first) and $13 writes them (the same, then the sectors). drive.c answers both on ti99_8/dskN.dsk images. It asks only for drives 101 and 102 : DSK1 is #4, DSK2 is #5. With the 4A's disks, IV.12 lists the volumes and runs the IV.0 Filer and Editor. The IV.0 compiler compiles a program to #4, and X(ecute runs it.
- **Step 5 (the p-code card) :** not needed.
- **Step 7 :** make test has 6 p-System checks : the command line, #5 listed, the Filer, HELLO compiled, HELLO.CODE written, HELLO run. source/scripts/ucsddisk.py puts HELLO.TEXT on the image first.
- **Step 8 :** documents/pascal.md, the p-System's own guide (the user, 2026-12-19).
- **Still to do :** step 6 (the GROMs as source : parked 2026-12-19 for the Turtlegraphics work ; the user chose the TMS9995 code commented and the p-code volume as labelled data) ; the open questions below.
- **The assembler and linker in Python (the user, 2026-12-19, for the Turtlegraphics fix) : done.** source/scripts/ucsdasm.py (TI's IV.0 9900 assembler's language : .PROC / .FUNC / .RELPROC, .REF / .DEF / .PUBLIC / .PRIVATE / .CONST, macros, .IF, local labels, .ASECT, .INCLUDE), source/scripts/ucsdlink.py (EXTERNALs linked into a compiled host), source/scripts/ucsdcode.py (dump, compare). The formats are from UCSD's Internal Architecture manual (2232400, pascal.hansotten.com ; its text layer and the Assembler Software Library's in (a directory on the owner's PC)) and TI's Assembler / Linker scans (OCR of the language, directive and Linker chapters in (a directory on the owner's PC)). documents/reference/turtle (the user, 2026-12-19 : the code to build it there) : the unit's sources, TI's code files, a Makefile ; make check finds TURTLEUASM, BITUASM and the linked TURTLEUNIT the same as TI's in all they use. Learnt : RelocEnd is one word ; EXITIC points to the top of the routine's relocation list ; a .PUBLIC word gets 2 x BaseOffset + 8 ; the linker puts the routines where the host's dictionary was, in library order, then the dictionary, then one relocation list ; TI's tools leave buffer junk in unused bytes ; TI's assembler writes the linker records in an order not found (not insertion, tree or a simple hash) : nothing depends on it.
- **The Editor by keys : done.** ETX is CTRL C, as on the 4A ; -type and control.py's type have `\cX` for CTRL X. make test types a program in the Editor, writes, compiles and runs it (7 p-System checks, 56 in all). documents/pascal.md has the keys. make upload / uninstall (PREFIX, ~/.local by default) copies the emulator and the tools.

## The material

- **Disks (in documents/reference/ucsd pascal) :** COMPILER.DSK, ASM-LNK.DSK and EDT-FIL.DSK, from TI's p-System for the 4A (IV.0, on the p-code card).
- **Manuals :** pascal.hansotten.com/ucsd-p-system/texas-instruments-and-ucsd/ (plain http ; its https fails). It has TI's Compiler, Assembler / Linker, Editor / Filer / Utilities, Turtlegraphics and p-code card manuals, the user guide, SYSMAP.TXT and Multisupport.txt. It also has the April 1983 UCSD p-System IV reference set (Operating System Reference, Internal Architecture, Configuration), more disks (UCSD-UTI, turtle, two 5.25" sets) and the p-code card's ROMs (TI99pcoderoms.zip).
- **Videos :** "MESS-QMC2 - TI-99/8 P-code card built-in OS (V3.0) and Pascal 4.12" (youtube.com/watch?v=buTeBJYxYu0) shows the built in IV.12 working in MESS. "SDD 99 Prototype running the UCSD P-System" (youtube.com/watch?v=vBTiK_QwCQo) shows a prototype running it.

## The steps

1. **Documents : the Lynx conversion** (the user, 2026-12-19). TI's p-System manuals typeset into documents/reference/pascal, the way the Camputers Lynx and Action! manuals were done ((a directory on the owner's PC)) :
   - the scans as pages, 150dpi to read and 300dpi to check (pages/, hi/) ; tesseract's OCR (ocr/) as the start ;
   - the text marked up in the typesetter's conventions (# chapters, ## sections, ``` listings, | tables, > keys and messages), proofread page by page against the 300dpi images. Check every number : the slashed zero OCRs as 8, 6, 9 or @ ;
   - screen drawings and diagrams cropped from the 300dpi pages as images (crop.py, blocks.py, half.py in (a directory on the owner's PC)) ;
   - typeset with (a directory on the owner's PC) into documents/reference/pascal/NAME.pdf ; the marked up sources kept with the other manuals' in (a directory on the owner's PC) (pascal/), the scans not committed.

   In order of use here : TI's user guide (and SYSMAP.TXT, Multisupport.txt, which are text already), the Editor / Filer / Utilities, the Compiler, the Assembler / Linker, the p-code card, Turtlegraphics. The UCSD reference set (Operating System Reference, Internal Architecture, Configuration) is long : read it as it is for the p-machine, its memory use and the BIOS / disk units ; typeset it only if the user asks.
2. **How it reaches a disk.** Trace a volume search ("E. List the files on a disk") :
   - What does it call : the Hexbus DSR (stage 12's drive.c already takes a sector command, $13, on a dskN.dsk image), a PEB disk DSR at $FF4000 (sboot's sector read convention, the 4A's subprogram >10), or its own BIOS code in the Pascal ROM ?
   - Which unit numbers (#4, #5, #9 ...) go to which device, and what is the "RAMDISK" it offers ?
   - The secondary boot : is it on a boot disk (sector 0, or a file), and what does "G(o" boot ?
3. **Its disks.** The 4A disk images (90K, SSSD) as p-System volumes on the SD card, by sector. Mount them as the 99/8's p-System expects (a Hexbus drive, or the DSR it calls), so that #4 lists COMPILER: and so on.
4. **Its programs.** Check whether IV.12 runs the 4A's IV.0 SYSTEM.EDITOR, SYSTEM.FILER and SYSTEM.COMPILER (E(dit, F(ile, R(un), or which parts of them it needs. Run them from EDT-FIL and COMPILER.
5. **The fallback.** Only if the built in one can't be made to work : the 4A's p-code card as a PEB card (CRU $1F00 : its DSR ROMs at $FF4000, banked, and its own GROMs), from TI99pcoderoms.zip, in 4A mode.
6. **The GROMs as source** (the user, 2026-12-19). Disassemble and comment the $F840, $F850 and $F860 libraries (the boot block, TMS9995 code, p-code and data) into documents/reference/rom-source, built with as9995 and compared byte for byte in its make, as ROM0, ROM1 and the system GROMs are. The Pascal ROM too, if time allows.
7. **Checks** in make test, headless :
   - the p-System's command line and its date ;
   - a volume listed ;
   - a small program edited, compiled and run from a disk image (screenshot and -state).
8. **Documents.** documents/usage.md gets a p-System section : the disks, the volumes, an example session. hardware.md and enhancements.md get what was learnt.

## Open questions

- ~~$F850 / $F860, or $F880 / $F8C0 (equate99.asm), for libraries 1 and 2 ?~~ Settled (2026-12-19) : $F850 / $F860. Traced over a boot, the Filer, the Editor and a compile, the p-System reads all three libraries ($F840 about 61K bytes in 307 runs, $F850 12K in 29, $F860 418 bytes in 140 short runs : data looked up). Nothing reads a GROM port at $F880 / $F8C0, which go through the mapper.
- Is the "Temporary, disk based" secondary boot what these ROMs use, or did it move into the GROMs ?
- How much of the 4A's IV.0 software IV.12 can run.

### The Turtlegraphics disk (it works, changed)

turtle.dsk (pascal.hansotten.com) is a PC99 track dump : converted to sectors it is TURTLE: (720 blocks, 40 files), Anders Persson's unit for the 4A's p-code card. On the 99/8 it stops with "VDP RAM space not reserved for graphics". It is tied to the 4A's IV.0 : the VDP at >8800 / >8C00 (the 99/8 native mode's is at >F810 / >F812), the PME's workspace at >8380, its VDP register copies at >2810 (IV.12 has a table, >8000 >81F0 ... >8717, at >2ED8 / >6D48 / >FACC / >D108), the keyboard buffer pointers at >288A / >288C, the VDP reservation words at >2780 / >2782, >2CC6 (the screen width) and a ROM routine at >47D2 (the screen put back). IV.12 at the prompt uses VDP RAM only at >0000->0C7F (the 4A's text mode layout : the colour table at >0BC0, sprites at >0C00), so no reservation is needed.
A port needs the assembly units reassembled, and the 4A's assembler (ASM-LNK) does not yet work on IV.12 : every instruction after .PROC is "error 18 : invalid structure" (.PROC itself is not taken), with 9900.OPCODES on #4 and #5. So they are built on the PC now (documents/reference/turtle, source/scripts/ucsdasm.py and ucsdlink.py). IV.12's own code (the Pascal ROM, GROM 0 of $F840) uses only >F810 (data) and >F812 (status, address) for the VDP, reading and writing. What was looked for next : IV.12's console (where it keeps its VDP register copies, whether it has a keyboard buffer in VDP RAM, its screen put back, its screen width, its VDP memory reservation), then the unit changed for it ; the Pascal part (turtleupas.text) recompiled on the emulator with the IV.0 compiler.

**The port works (2026-12-28).** It is in documents/reference/turtle/ti99_8 (`make ti99_8` ; ignored by git, as it is Anders Persson's). What it took, all found from traces of IV.12 :

| | |
| --- | --- |
| The unit's name | TURTLE99. IV.12 has its own unit TURTLEGRAPHICS in its GROMs ($F850, 2 and 3 : "Display_scale parameters are illegal"), and that one is taken before a library's. |
| The library | X(ecute with `L=#4:USERLIB`, a text file with the unit's code file in it. Without it, "Unit TURTLE99 not found". |
| The interpreter's workspace | >F108. >F128 is the console and disk routines'. With >F128 a program stopped for good when DRAWLINE returned. |
| VDP register copies | >FACC to >FADA, R0 to R7. With bit 1 of R0's set, IV.12 leaves the screen alone. |
| VDP table addresses | >FC58 the text, >FC5A the colours, >FC5C the characters, >FC5E the sprites. |
| The screen's width | >FC3C. |
| The text put back | The routine is at >E14C, but in the console's page, which isn't mapped while the interpreter runs : calling it from a unit runs other code. So TEXTMODE writes CHR(141) after it has put the tables back. That clears to the end of the line, and draws all the text from the copy that IV.12 has in memory. |
| Interrupts | IV.12's interrupt routine reads the VDP's status, which spoils an address being written. The unit's VDP routines have LIMI 0 ; their RTWP puts it back. |

IV.12's console also takes 12 (clear all), 30 (go to a place), 130 (home), 136 to 139 (left, right, down, up) and 142 (clear to the end of the screen). These are from reading its code : only 141 was tried.

Checked on the PC, with two programs compiled there (square.text and tree.text, beside the unit) : lines, colours, SUBSTITUTE, DRAW, ERASE, REVERSE and NONE, VIEWPORT, W_STRING, W_CHAR, text mode and back twice, READLN after it, and the command line at the end. Not tried : OVERWRITE, UNDERWRITE, COMPLEMENT, INITTURTLE, HARDCOPY, the disk's own test programs, and the board.
