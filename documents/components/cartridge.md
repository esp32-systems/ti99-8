# The cartridge file (.ti8)

One file for each cartridge, not compressed, so the emulator needs no zip code and the board loads it in a few reads (the user, 2026-12-18). source/scripts/convertcarts.py makes them once, on the PC, from the TOSEC style dumps. The pattern is studio4's .st4.

## The header : 256 bytes

| Offset | Size | |
| --- | --- | --- |
| 0 | 4 | "TI8C" |
| 4 | 1 | The version : 1 |
| 5 | 1 | The number of blocks, 1-32 |
| 6 | 1 | Flags : bit 0, RAM at $7000-$7FFF (Mini Memory) ; the others 0 |
| 7 | 1 | 0 |
| 8 | 32 | The title, ASCII, padded with 0 : the dump's name without its (...) and [...] (a cartridge's own header names its first program : often a language, "ENGLISH") |
| 40 | 88 | 0 |
| 128 | 4 x 32 | The blocks : a type byte, a number byte, the size in bytes / 256 (two bytes, high first) ; unused entries 0 |

The blocks' data follow the header, in the table's order, each its size long. The file's length is 256 plus the blocks' sizes.

## The blocks

| Type | Number | Size | |
| --- | --- | --- | --- |
| 'G' | 3-7 | 6K or 8K | GROM n (GROM address $2000 x n). 6K is a real GROM : its last 2K read as the OR of the two 2K before. 8K is all as given (a GRAM or a dump with all 8K). |
| 'C' | 0 | 8K x banks | The ROM at $6000-$7FFF, its banks one after another, 1, 2, 4 ... 64 of them. A write to $6000 + 2n chooses bank n (the bank count's low bits of n). |

A cartridge has at least one block ; no two blocks of the same type and number.

## On the 99/8

The GROMs are on the system library ($9800 / $F830), as the 4A's cartridge GROMs ; the ROM is at physical $FF6000-$FF7FFF (the power on map puts it at logical $6000 in 4A mode). Mini Memory's RAM is at $7000-$7FFF of its ROM's space. The OS menu lists the ROM's programs (a header at $6000 starting >AA) as well as the GROMs' (documents/reference/rom-source/grom0/monitor.gpl, Build).

## Making them

    python3 source/scripts/convertcarts.py <directory of zips> <output directory>

The zips' files : .g GROMs from GROM 3 (8K a GROM, the last perhaps short), .c the ROM's first bank, .d its second, .bin (the largest over 8K the GROMs, or an 8K one that is a GROM : its last 2K is the OR of the two before ; then the 8K ones the first and second banks). An 8K .g after the GROMs, that isn't one, is the ROM (Demon Attack). A cartridge in parts ("Part 1 of 2", "File 1 of 2") is put together from all its zips. Mini Memory (its name) gets the RAM flag.
