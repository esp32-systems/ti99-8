# The memory

source/components/ti99_8/src/ti8_memory.c : the logical decoder (VAQUERRO), the 2K SRAM, the mapper (AMIGO) and the physical decoder (MOFETTA). Written from the Mapper Specifications, the Armadillo Product Specifications (documents/reference/manuals) and MAME's 998board.cpp ((a directory on the owner's PC) : read, not copied). The checks are source/tests/memory (make there, or make test at the top).

## A logical access

Decoded in this order. "Read" / "write" : the device answers only that ; the other goes on down the list (as MAME has it : VAQUERRO decodes each port for one direction).

| | 4A mode (CRUS = 1) | Native mode (CRUS = 0) |
| --- | --- | --- |
| Mapper port (address & $FFF1) | $8810 | $F870 |
| Sound, write (address & $FFF1) | $8400 | $F800 |
| SRAM | $8000-$87FF | $F000-$F7FF |
| ROM0 | $0000-$1FFF, read | - |
| VDP | $8800 read, $8C00 write (bit 1 : status / address) | $F810 |
| Speech | $9000 read, $9400 write | $F820 |
| System GROMs | $9800 read, $9C00 write | $F830 |
| GROM libraries, when PTGEN* = 0 | $F840 p-System library 0, $F850 P8, $F860 P3 | the same |
| Anything else | through the mapper | through the mapper |

- The SRAM is $8000-$87FF in 4A mode, as the Mapper Specifications' decode equation (3.10.1) and MAME have it, not $8000-$83FF as the Armadillo specification's map shows : the ROM puts XOP 5's workspace at $8410. The sound chip's port is decoded first, so a write to $8400 goes to the sound chip and a read gives the SRAM.
- A write to $0000-$1FFF in 4A mode goes through the mapper (ROM0 answers reads only).
- The devices are calls the application sets (MEMSetDevice) ; until each stage writes its device, it reads 0 and ignores writes.

## The mapper

- 16 registers : bits 31-29 the W, X, R protect bits, bits 23-0 the base. The physical address is the base plus the logical address's low 12 bits (the base need not be 4K aligned).
- A byte written to the port : 0000 fff1 loads map file f from the SRAM (at $40 x f), 0000 fff0 saves it ; anything else is ignored. The CPU is held for the 64 byte burst : 64 wait cycles.
- Reading the port gives the violations (bit 7 W, 6 X, 5 R) and clears them. MEMViolation() says one is waiting : it is to pull the 9901's INT1 (stage 5).
- Protection (MAME has none ; the Mapper Specifications 3.4) : a write to a W page is not done ; a data read of an R page is done, and flagged (the instruction's own words, its fetches, are not data reads) ; an instruction in an X page is flagged and runs. Only accesses through the mapper are checked.
- At power on the map is all zero (no hardware sets it : 3.15) ; a reset keeps it. The ROM's dummy read of $2000 needs nothing.

## The physical space

| Physical | |
| --- | --- |
| $000000-$00FFFF | DRAM |
| $010000-$02FFFF | The expansion RAM (-noexpansion : nothing) |
| $F00000-$F03FFF | The Pascal ROM |
| $FF4000-$FF5FFF | CRU $1700 on : ROM1 $6000-$7FEF and OSO's registers at $FF5FF0 ; else CRU $2700 on : ROM1 $4000-$5FFF ; else nothing (the PEB's cards). |
| $FF6000-$FF9FFF | The cartridge (a device call, offset $0000-$3FFF) |
| $FFA000-$FFDFFF | ROM1 $0000-$3FFF |
| Anything else | Nothing : reads 0 |

A physical access takes one more CLKOUT cycle than a logical one : the Mapper Specifications 3.1.2.1 make a physical cycle three clocks. (The TMS9995's automatic first wait state, one per byte, is the CPU's.) The VAQUERRO dead times for the GROMs and the VDP come with those devices (stages 6 and 7).

## CRU

Until the 9901 is written (stage 5), its output bits come straight here : bit 20 (P4) is CRUS, bit 21 (P5) is PTGEN* (0 turns the GROM libraries on). CRU $1700 turns the Hexbus on, $2700 the internal DSR ; $2702 (any odd bit of the $2700 card, as MAME) resets the machine before the next instruction : the CPU, 4A mode, the GROM libraries and DSRs off, the map and the memory kept.

## The fast path

The CPU reads and writes through a table of 16 pages (memReadPage / memWritePage) : a page that is all plain memory (DRAM, the expansion RAM, ROM0, ROM1, the Pascal ROM, the internal DSR) is a pointer, with the wait states for it ; anything else is NULL and goes to MEMRead / MEMWrite. The table is made again when the map, the mode or a CRU bit changes. The checks compare the two paths over every address for 200 random maps.

## Start up

ROM0's reset code (INTSIM, >0D2A) sets CRUS and PTGEN*, reads $2000, makes map file 0 from the table at >0C0E and loads it, reads the GROM bases, and runs XOP 4,5 (Initm), which maps 4K blocks in turn and writes a pattern until one fails : the top of memory, in XOP 5's R8 / R9 ($8420). It finds $030000 (with the expansion RAM) or $010000. Without the GROMs (stage 7) the GPL interpreter then runs on nothing.

## Speed

On the board, running ROM0 (2026-12-18) : 2685 kHz, the full speed, 34% busy ; it could reach 7750 kHz (2.9 x). The stage 2 benchmark with flat memory was 25% busy (10.4 MHz). Most of the difference is the scratchpad : the workspace ($83E0) is in page 8, which holds devices too, so every register access takes the slow path. A finer table (256 byte pages) would make the scratchpad fast.
