# The UCSD p-System (Pascal)

The TI-99/8 has the UCSD p-System, version IV.12, built in, as the real machine was meant to. In the emulator it runs with the disks of the TI-99/4A's p-System (version IV.0, on the P-Code Card): its Filer, Editor and Pascal compiler run on the 99/8's system.

Everything here was found by trying it on the emulator. TI's manuals for the 4A's p-System are in documents/pascal, typeset from the scans. documents/develop/ucsd.md is the plan for this part of the work.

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

The p-System uses disk images, not the DSKn folders that Extended BASIC II uses (documents/files.md). An image is the 4A's 90K disk (360 sectors of 256 bytes, the usual .DSK format), placed on the storage (the SD card) as:

| Storage file | Drive | p-System unit |
| --- | --- | --- |
| `ti99_8/dsk1.dsk` | DSK1 | #4 |
| `ti99_8/dsk2.dsk` | DSK2 | #5 |

The p-System reads and writes them a sector at a time through the Hexbus (drive.c, commands $12 and $13). It asks only for the first two drives. A volume can be named by its unit (`#4:`) or by its name (`EDT/FLR:`).

documents/ucsd pascal has three of the 4A's disks:

| Image | Volume | Holds |
| --- | --- | --- |
| EDT-FIL.DSK | EDT/FLR: | SYSTEM.FILER, SYSTEM.EDITOR, SYSTEM.PASCAL, SYSTEM.SYNTAX (the compiler's error messages), MODRS232.CODE |
| COMPILER.DSK | COMPILR: | SYSTEM.COMPILER, SCREENOPS.CODE, COMMANDIO.CODE, SYSTEM.LIBRARY |
| ASM-LNK.DSK | ASM/LNK: | SYSTEM.ASSMBLER, SYSTEM.LINKER, 9900.OPCODES, 9900.ERRORS |

A good set-up for writing Pascal: EDT-FIL as DSK1 (#4), COMPILER as DSK2 (#5). On the board, copy them to the SD card with `build/control` (documents/control.md):

```
build/control put "documents/ucsd pascal/EDT-FIL.DSK" ti99_8/dsk1.dsk
build/control put "documents/ucsd pascal/COMPILER.DSK" ti99_8/dsk2.dsk
```

Change a disk image between programs, at the command line. How soon the p-System notices a changed disk is not checked yet : as on the 4A, I(nitialize, or the Filer's V(olumes, should make it look again.

## Files on the PC : scripts/ucsddisk.py

`scripts/ucsddisk.py` lists a disk image's p-System volume, and copies files to and from it. A text file is turned into, and out of, the p-System's own text format (a header block, then 1024 byte pages of lines):

```
scripts/ucsddisk.py dsk1.dsk ls                       # the files
scripts/ucsddisk.py dsk1.dsk put hello.txt HELLO.TEXT # a Pascal source, from plain text
scripts/ucsddisk.py dsk1.dsk get HELLO.TEXT hello.txt # and back
scripts/ucsddisk.py dsk1.dsk get HELLO.CODE           # any file, as it is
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

The compiler writes HELLO.CODE to #4. Typing the program in with the Editor (E, I(nsert, the text, ETX, Q(uit, W(rite) should work too, but is not tried yet : see the keys below.

## The keys

The p-System reads the 99/8's keyboard; the PC keys are those of documents/use.md (Alt is FCTN, the arrows are FCTN E S D X, Escape is FCTN 9 ...). The p-System's own special keys (ETX to end an insertion in the Editor, the flush and stop keys ...) are described in TI's manuals in documents/pascal, from the 4A; which 99/8 keys they are is yet to be checked.

## What is known not to work, or not tried

- **Drives:** only #4 and #5. DSK3 (#9 on the 4A) is not asked for.
- **Not tried yet:** the Assembler and Linker (ASM-LNK.DSK); Turtlegraphics; the 4A's other disks (UCSD-UTI, turtle).
- **Formatting:** G(o's "Format a new disk" is not tried. A blank image can be made by copying one and clearing its directory with the Filer's Z(ero.
- **Dates:** files written on EDT-FIL got the date 7-May-84, from the volume's directory, not today's. S(et date shows 13 September 1983 at the start.
