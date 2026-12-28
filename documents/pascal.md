# The UCSD p-System (Pascal)

The TI-99/8 has the UCSD p-System, version IV.12, built in, as the real machine was meant to. In the emulator it runs with the disks of the TI-99/4A's p-System (version IV.0, on the P-Code Card): its Filer, Editor and Pascal compiler run on the 99/8's system.

Everything here was found by trying it on the emulator. TI's manuals for the 4A's p-System are in documents/reference/pascal, typeset from the scans. documents/development/ucsd.md is the plan for this part of the work.

## Starting it

At the title screen press a key, then **B** for P-SYSTEM. After a few seconds the p-System's command line appears at the top of the screen:

```
Command: E(dit, R(un, F(ile,? [IV.12 B]
```

`?` shows the rest of the commands (G(o, S(et date ...). Each is one key.

| Key | |
| --- | --- |
| E(dit | SYSTEM.EDITOR, from a disk |
| R(un | compile the workfile if it has changed, and run it |
| F(ile | SYSTEM.FILER, from a disk |
| C(omp | SYSTEM.COMPILER, from a disk |
| X(ecute | run a code file : `#4:HELLO` runs #4:HELLO.CODE |
| G(o | TI's "SPECIAL p-SYSTEM COMMANDS" menu, built in : run a program, copy a disk or a file, delete a file, list the files on a disk, format a disk, clear a directory |
| S(et date | the date (it starts at 13 September 1983) |

The commands not built in need their program on a disk that is in a drive: SYSTEM.EDITOR, SYSTEM.FILER, SYSTEM.COMPILER ...

## The disks

The p-System uses disk images, not the DSKn folders that Extended BASIC II can use (documents/files.md). An image is the 4A's 90K disk (360 sectors of 256 bytes, the usual .DSK format), placed on the storage (the SD card) as:

| Storage file | Drive | p-System unit |
| --- | --- | --- |
| `ti99-8/dsk1.dsk` | DSK1 | #4 |
| `ti99-8/dsk2.dsk` | DSK2 | #5 |

The p-System reads and writes them a sector at a time through the Hexbus (drive.c, commands $12 and $13). It asks only for the first two drives. A volume can be named by its unit (`#4:`) or by its name (`EDT/FLR:`).

documents/reference/ucsd pascal has three of the 4A's disks:

| Image | Volume | Holds |
| --- | --- | --- |
| EDT-FIL.DSK | EDT/FLR: | SYSTEM.FILER, SYSTEM.EDITOR, SYSTEM.PASCAL, SYSTEM.SYNTAX (the compiler's error messages), MODRS232.CODE |
| COMPILER.DSK | COMPILR: | SYSTEM.COMPILER, SCREENOPS.CODE, COMMANDIO.CODE, SYSTEM.LIBRARY |
| ASM-LNK.DSK | ASM/LNK: | SYSTEM.ASSMBLER, SYSTEM.LINKER, 9900.OPCODES, 9900.ERRORS |

A good set-up for writing Pascal: EDT-FIL as DSK1 (#4), COMPILER as DSK2 (#5). On the board, copy them to the SD card with `source/scripts/control.py` (documents/components/control.md):

```
source/scripts/control.py put "documents/reference/ucsd pascal/EDT-FIL.DSK" ti99_8/dsk1.dsk
source/scripts/control.py put "documents/reference/ucsd pascal/COMPILER.DSK" ti99_8/dsk2.dsk
```

Change a disk image between programs, at the command line. How soon the p-System notices a changed disk is not checked yet : as on the 4A, I(nitialize, or the Filer's V(olumes, should make it look again.

## Files on the PC : source/scripts/ucsddisk.py

`source/scripts/ucsddisk.py` lists a disk image's p-System volume, and copies files to and from it. A text file is turned into, and out of, the p-System's own text format (a header block, then 1024 byte pages of lines):

```
source/scripts/ucsddisk.py dsk1.dsk ls                       # the files
source/scripts/ucsddisk.py dsk1.dsk put hello.txt HELLO.TEXT # a Pascal source, from plain text
source/scripts/ucsddisk.py dsk1.dsk get HELLO.TEXT hello.txt # and back
source/scripts/ucsddisk.py dsk1.dsk get HELLO.CODE           # any file, as it is
```

`put` puts the file in the first gap on the volume big enough for it, and replaces a file of the same name.

## An example : Pascal, compiled and run

With EDT-FIL as DSK1 and COMPILER as DSK2, and this program put on DSK1 as HELLO.TEXT (above):

```
PROGRAM HELLO;
VAR I : INTEGER;
BEGIN
  FOR I := 1 TO 3 DO
    WRITELN('HELLO FROM THE 99/8 ', I)
END.
```

Start the p-System, then:

```
C                         (compile)
Compile what text? #4:HELLO
To what codefile? #4:HELLO
Pascal compiler - release 99/4 IV.0 C1a-
...
5      lines compiled
X                         (execute)
What file? #4:HELLO
HELLO FROM THE 99/8 1
HELLO FROM THE 99/8 2
HELLO FROM THE 99/8 3
```

The compiler writes HELLO.CODE to #4.

Or with the Editor : E, Return (no workfile), I(nsert, type the program, then CTRL C (ETX) to end the insertion. Q(uit, W(rite and a name (`#4:T`) save it as #4:T.TEXT ; E(xit goes back to the command line, and C(omp and X(ecute as above.

## Turtlegraphics

Anders Persson's Turtlegraphics unit for the 4A draws on the bit-map screen from Pascal. As it is on its disk it doesn't run on the 99/8, but a changed one does, called `TURTLE99`. The unit is their work, so neither it nor the changed one is in the repository. How it was changed is in `development/ucsd.md`.

Put the changed unit on DSK1 as TURTLE99.CODE, and a text file USERLIB.TEXT with the one line `#4:TURTLE99`. A program names the unit so:

```
PROGRAM SQUARE;
USES (*$U #4:TURTLE99.CODE *) TURTLE99;
VAR I : INTEGER;
BEGIN
  GRAFMODE;
  PEN_COLOR(RED1);
  PEN_MODE(SUBSTITUTE);
  FOR I := 1 TO 4 DO
  BEGIN
    MOVE(60);
    TURN(90)
  END;
  READLN;
  TEXTMODE
END.
```

Compile it as any other. To run it, X(ecute needs the library's name too, or it says "Unit TURTLE99 not found" :

```
Execute what file? #4:SQUARE L=#4:USERLIB
```

- PEN_MODE's SUBSTITUTE and OVERWRITE use the pen's colour. DRAW, ERASE and REVERSE leave the colours as they are.
- **Its name can't be TURTLEGRAPHICS** : the 99/8 has a unit of that name built in, with other procedures, and a program would get that one. How to use the built in one from Pascal wasn't looked for.

## The keys

The p-System reads the 99/8's keyboard ; the PC keys are those of documents/usage.md (Ctrl is CTRL, Alt is FCTN). Its special keys are the 4A's (TI's Editor manual, page 8) :

| Key | TI keys | PC keys | |
| --- | --- | --- | --- |
| <etx> | CTRL C | Ctrl C | ends a command, keeping the changes (an insertion ...) |
| <esc> | CTRL . | Ctrl . | ends a command, dropping the changes |
| <tab> | CTRL I | Ctrl I | the next tab |
| <del> / <ins> | FCTN 1 / FCTN 2 | Delete / Insert | a character, in X(ch |
| <break> | FCTN 4 | Alt 4 | stop the program |
| <stop> | FCTN 5 | Alt 5 | suspend the program until pressed again |
| <alpha lock> | FCTN 6 | Alt 6 | upper case on and off |
| <screen left> / <screen right> | FCTN 7 / FCTN 8 | Alt 7 / Alt 8 | the text 20 columns left / right |
| <line del> | FCTN 9 | Escape, Alt 9 | delete the line |
| { } [ ] | FCTN F, G, R, T | Alt F, G, R, T | (the PC's own [ and ] work too) |
| the arrows | FCTN E S D X | the arrows | |

ETX, ESC, line delete and the arrows were tried on the emulator ; the others are as the 4A's manual has them. Note that the PC's Escape key is the TI's BACK (FCTN 9), which the p-System takes as line delete, not escape : use Ctrl . for escape.

In -type and control.py's type, `\cC` presses CTRL C.

## What is known not to work, or not tried

- **Drives:** only #4 and #5. DSK3 (#9 on the 4A) is not asked for.
- **Not tried yet:** the Assembler and Linker (ASM-LNK.DSK); the 4A's other disks (UCSD-UTI); Turtlegraphics' HARDCOPY, to a printer.
- **On the board:** the same as on the PC : HELLO compiled and run there (2026-12-19).
- **Formatting:** G(o's "Format a new disk" is not tried. A blank image can be made by copying one and clearing its directory with the Filer's Z(ero.
- **Dates:** files written on EDT-FIL got the date 7-May-84, from the volume's directory, not today's. S(et date shows 13 September 1983 at the start.
