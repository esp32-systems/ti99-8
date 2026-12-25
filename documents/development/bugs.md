# TI-99/8 bugs found after the 23 July 1983 release

TI's bug list is `documents/reference/rom-source/notes/bug.txt` ("99/8 Bugs found after 7/23/83 release", last update 8/25/83, with entries up to 9/19). Each bug is checked here against `documents/reference/rom-source`.

**What the source shows.** The source assembles byte for byte to the ROM and GROM dumps, so it is the same as the ROMs. Its changed lines are marked in columns 73-80 with the programmer's initials and the date (ATA, GFH, JF). `source/scripts/srcformat.py` removes those marks, but they are in `documents/reference/rom-source/original.zip`. The last marks are dated 9/20/83, after every date in the bug list.

The line numbers below are those of the reformatted files. They are the same as in the originals.

| Status | Meaning |
|---|---|
| **Fixed** | The fix described is in the source, usually with a dated change mark. |
| **Fixed (differently)** | Corrected, but not in the way the bug list describes. |
| **Probably fixed** | Some evidence, but not conclusive. |
| **Not fixed** | TI's own note says it was not fixed, or no fix is recorded and the source shows none. |
| **Not a ROM fix** | The cure was outside the system ROMs and GROMs. |
| **Can't tell** | Nothing in the source identifies the change. |

## Summary

| # | Bug | Status |
|---|---|---|
| 1 | TEMP2 and LNBUF+2 share a location, so READ locks up | Fixed |
| 2 | IF-THEN-ELSE: tail remark; `THEN ln :: stmt` | Fixed |
| 3 | `RPT$("A",4090)` gives a spurious warning | Fixed |
| 4 | Expander RXD: INV R8 too early | Fixed |
| 5 | CALL LOAD reports no I/O error code | Fixed |
| 6 | RUN does not reset ON WARNING | Fixed |
| 7 | CALL ERR breaks RETURN NEXT | Fixed |
| 8 | Parameter passing through nested subprograms (arrays) | Probably fixed |
| 9 | CALL INIT loses open files; a garbage collection flaw | Probably fixed |
| 10 | VAL errors on correct input | Fixed |
| 11 | CALL SOUND crashes VDP | Fixed |
| 12 | `IF c THEN GOSUB x ELSE s1::s2` | Fixed |
| 13 | BREAK line-number: no proper CONTINUE | Fixed |
| 14 | CALL LOAD does not close its file on a data error | Fixed |
| 15 | RANDOMIZE expr: no tail remark or `::` | Fixed |
| 16 | DELSPRITE resets all sprite parameters | Fixed |
| 17 | CALL CHARSET resets more than the 99/4 set | Fixed |
| 18 | Joystick scan leaves keyboard 1 or 2 selected | Fixed |
| 19 | `:: ::` not accepted | Fixed |
| 20 | POSITION returns 0-255, not 1-256 | Fixed |
| 21 | Warning messages garbled by lower-case graphics | Fixed |
| 22 | SAVE ...,MERGE after RUN/break runs the program | Fixed |
| 23 | `PRINT USING "###.":0` gives `   .` | Fixed |
| 24 | ACCEPT AT bloops at the wrong time | Fixed |
| 25 | RUN DSK / RUN "DSK1.x" locks up | Fixed |
| 26 | GPL bit-reversal routine broken | Fixed |
| 27 | A breakpoint is not cleared after anything but RUN or CON | Can't tell |
| 28 | CNS rounding overflow (123 in .DD gives 124) | Not fixed |
| 29 | ON ERR does not do CLSALL (see 40) | Fixed (differently) |
| 30 | CALL LOAD cannot load games AORG'd at >2000 | Not a ROM fix |
| 31 | Module ROM not mapped back after XML2 SPGROM | Fixed |
| 32 | Disk Speak & Spell does not run | Not fixed |
| 33 | Scott Foresman Addition/Subtraction II speech | Not a ROM fix |
| 34 | OPEN ...,SEQUENTIAL n does not preallocate records | Not fixed |
| 35 | ROM-only applications must be allowed | Fixed |
| 36 | Very large programs saved on a 99/8 will not load on a 4A | Not fixed |
| 37 | SAVE writes a wrong line length (code pool allocation) | Can't tell |
| 38 | Sprite flashes in the wrong place: Y written before X | Fixed |
| 39 | CALL MOTION zeroes the partial motion | Fixed |
| 40 | ON ERR / RETURN NEXT after an I/O error; LUNO stays in use | Fixed (differently) |
| 41 | `ON 100,120 ,130` crunches wrongly | Fixed |
| 42 | Global move-up write-protects its destination | Fixed |

**Totals:**
- 32 fixed (2 of them differently from the list)
- 2 probably fixed
- 4 not fixed
- 2 not ROM fixes
- 2 can't tell

## Details

**1. TEMP2 / LNBUF+2.** Fixed.
- `include/equateg.gpl:432`: `Lnbuf equ >2A4`, marked ATA 7/28. Nothing else is at >2A4-2A7, and Temp2 is >42.
- `grom2/fmex.gpl:1081`: the old `DCLR @LNBUF` is commented out (ATA 7/28).

**2. IF-THEN-ELSE.** Fixed. `rom1/parse.asm:667-727` has the new handler, marked ATA 7/29 and GFH 8/01.
- It skips THEN, and continues `IF false THEN ln :: more` (`jmp Symb10`).
- With no ELSE, it goes to `Nudnd1` (`If$5`).

**3. RPT$.** Fixed. `rom1/string.asm:704`: `jle Rept2` (ATA 7/29), as the list says.

**4. RXD.** Fixed. In `rom0/screen.asm:438`, `inv r8` (ATA 7/28) now comes after the validity test `jlt Twobit`.

**5. CALL LOAD error codes.** Fixed.
- `rom1/blwptab.asm:222`: DSRLNK's `srl r1,5` (ATA 7/29).
- `rom1/assmsup.asm:315`: `sla r0,4`, because the error handler wants the code in the most significant nibble (ATA 7/29).

**6. ON WARNING after RUN.** Fixed. `rom1/pscan99.asm:100`: `szcb @Hff,@Wrnflg`, in the symbol table clear-down (GFH 8/01).

**7. RETURN NEXT.** Fixed. `rom1/parse.asm:612-617` maps the line in: `xop @Linenm,3` and `xop @Text,3` (GFH 8/01).

**8. Nested subprogram parameters.** Probably fixed. The fix was in SUBPRGX (8/02), whose source is not on the disks; `rom1/subprgx.asm` is a disassembly. The ROMs were built from source changed up to 9/20, so the fix is probably in them, but it can't be seen.

**9. CALL INIT and open files.** Probably fixed. `rom1/blwptab.asm:248-271` (GFH 8/01) restores STREND after GETSTR and loops `More` up to `Txwin`, the end of the value stack. That looks like the "garbage collection vulnerability" fix, and the extended loop. The list dates the fix 8/02-8/03, and nothing is marked with those dates.

**10. VAL.** Fixed. `rom1/string.asm:402-419` (ATA 8/04, GFH): the trailing-blank scan, the length allowing for the added blank, and the last character made a terminator.

**11. CALL SOUND.** Fixed.
- `grom0/gsub.gpl:820-899` (GFH 8/08) builds the sound list in `Sndbuf`.
- `include/equate99.asm:195` puts `Sndbuf` at >85B0, CPU RAM (ATA 8/12), no longer in SLPAB.

**12. IF ... THEN GOSUB ... ELSE.** Fixed. `rom1/parse.asm:321-330` (ATA 8/04): NUDND handles ELSE specially (`Nudnd5`).

**13. BREAK and CONTINUE.** Fixed. `rom1/parse.asm:212`: `mov @Pgmptr,@Smtsrt` before `b @Brkpnt` (ATA 8/04).

**14. CALL LOAD closes the file.** Fixed. `rom1/assmsup.asm`:
- `Clsit` is at 586-599 (GFH 8/04).
- `Daterr bl @Clsit` is at 324 (ATA 8/05).

**15. RANDOMIZE.** Fixed. `rom1/parse.asm:1693`: `bl @Parse` / `byte Trem$` (ATA 8/05).

**16. DELSPRITE.** Fixed. `grom0/gsub.gpl:278`: the clearing of character and colour, `dclr ram(2(Spnum))`, is commented out (GFH 8/08).

**17. CALL CHARSET.** Fixed. `grom0/gsub.gpl:694-703` (GFH 8/08) restores only characters 32-95 and their colours.

**18. Joystick and keyboard.** Fixed. `rom1/flmgrsup.asm:49`: `clr @Keybd` in INITKB (ATA 8/07).

**19. `:: ::`.** Fixed. `rom1/parse.asm`:
- the statement table entry `data Smtsep` is at 826;
- `Smtsep` itself is at 238-240.

Both are marked ATA 8/08.

**20. POSITION.** Fixed. `grom0/gsub.gpl:224`: `dinc @Fac` (GFH 8/08).

**21. Warning messages.** Fixed. `grom1/pscan.gpl:1223-1270`: all upper case, with TI's note "changed ... by ATA on 8/10/83 because of existing programs that use lower case area for graphics characters".

**22. SAVE MERGE.** Fixed. `grom2/fmex.gpl:2563`: `br Lrma1` (ATA 8/08).

**23. PRINT USING "###.":0.** Fixed. In CNSLEA, `rom1/cnsxb.asm:752-753`, the two lines `mov @Wsm,r0` / `jne Cnsl03` are commented out. The list said to delete exactly two lines there; these carry no date mark.

**24. ACCEPT AT bloop.** Fixed. `grom1/pscan.gpl:76`: `dclr @Varw` at READ01 (ATA 8/10). The old copies at 140, 318 and 326 are commented out.

**25. RUN DSK lockup.** Fixed. `rom1/parse.asm`:
- 116-119 (ATA 8/12): no register restore if already in GPL mode (`abs @Sregfl`);
- 1361 and 1373: SREGFL is set and cleared.

**26. GPL bit reversal.** Fixed. In `rom1/x2subs.asm:285-305` (BITRVX), the byte read from VDP goes to R3, R4 collects the reversed bits, and R4 is written back. The code is right, but carries no date mark.

**27. Breakpoint not cleared.** Can't tell.
- The breakpoint code saves SMTSRT into `@Savepc+2` (`grom2/fmex.gpl:152`).
- BREAK saves `@Chptr` into SMTSRT (`grom2/fmex.gpl:323`).

Neither is dated, and no separate breakpoint variable can be found.

**28. CNS rounding overflow.** Not fixed: "NOT FIXED ... this is the same as EXTENDED BASIC."

**29 / 40. ON ERR and CLSALL.** Fixed differently.
- 29 added a CLSALL to ON ERROR. 40 removed it again: `grom1/pscan.gpl:916`, `* Call Clsall`, commented out (GFH 9/09).
- 40 said to put a CALL CLSALL in ERR$2B. Instead, ERR$2B calls `Delpab`, "Release the PAB" (`grom2/fmex.gpl:3364`, JF 9/09). That frees the LUNO without closing every file.

**30. Games AORG'd at >2000.** Not a ROM fix. The cure was a separate "universal loader", for the 4A as well as the 8. CALL LOAD in the ROMs is unchanged.

**31. SPGROM.** Fixed.
- `rom0/intsim.asm:1538-1540`: `Xtab9 data Asmcon,File99,Spgrom` is in ROM0 (JF 9/17).
- `grom0/monitor.gpl:251`: MONITOR uses `data Xml3,Spgrom` (JF 8/24).

**32. Disk Speak & Spell.** Not fixed. No fix is recorded, and no change was found.

**33. Scott Foresman Addition/Subtraction II.** Not a ROM fix. The cure was to re-release the module; the problem is a TMS5200C speech chip incompatibility.

**34. SEQUENTIAL n.** Not fixed: "NOT FIXED". This is in the Hexbus interface's behaviour, as on the CC-40.

**35. ROM-only applications.** Fixed. `grom0/monitor.gpl` (GFH 8/28):
- 222-238: the >5555 ROM-only application list;
- 292-299: names taken from the ROM;
- 337-346 and 366-370: starting them.

**36. Large programs to a 4A.** Not fixed: "NOT FIXED ... can only be fixed by rewriting the OS ... or re-releasing the 4A."

**37. Wrong line length on SAVE.** Can't tell. TI says the code pool allocation was fixed, after 9/2. The nearest dated change is `grom1/edit.gpl:396-398` and `980-981` (JF 9/07): "Allow for line number table entry" and "Restore PGMTOP for MEMFUL". That is about allocating space for a new line, and may or may not be this fix.

**38. Sprite flash.** Fixed. `grom0/gsub.gpl:969-973` (GFH 9/08): Y is saved in `Spyloc`, and Y and X are written together with one `dst`.

**39. CALL MOTION.** Fixed. `grom0/gsub.gpl:959`: `* dclr ram(2(Spnum))`, the clearing of the partial motion, is commented out (GFH 7/06).

**41. `ON 100,120 ,130`.** Fixed. `grom1/edit.gpl:697-698` (GFH 9/09): after a line number, the cruncher skips blanks (`Gtnb2X`) before looking for the comma.

**42. Global move up.** Fixed. `rom0/xops.asm:233-261` (JF 9/16-9/19): the move routines' window and carry handling was reworked, with the note "don't worry about the poss. of going through 15 MEG".
