# Files : the disk drives

How a program on the emulated TI-99/8 saves and reads files. The real machine had no disk controller of its own : its disk drive (the HX5102) was a Hexbus device. Here the Hexbus has four drives on it, and their files are kept on the storage : the SD card on the board, the `-storage` directory on the PC.

Every example here was tried in Extended BASIC II (2026-12-19).

## Where the files are

| Drive | Hexbus device | On the storage |
| --- | --- | --- |
| DSK1 | 101 (and 100) | `ti99_8/dsk1/` |
| DSK2 | 102 | `ti99_8/dsk2/` |
| DSK3 | 103 | `ti99_8/dsk3/` |
| DSK4 | 104 | `ti99_8/dsk4/` |

A drive can be a TI-99/4A's disk image instead (see below).

A drive's directory is made the first time a file is written to it. Each file is a TIFILES file (a 128 byte header and then the file's sectors as a TI disk holds them), named as on the TI : `DSK1.HELLO` is `ti99_8/dsk1/HELLO`. TIFILES is what Classic99, js99er and most TI tools use, so files can be moved between them and this emulator : copy them into a drive's directory. A name is 1 to 10 characters, and upper case is the TI's habit.

On the board, `source/scripts/control.py` (source/scripts/control.py, documents/components/control.md) copies files to and from the SD card over the USB-C port :

```
source/scripts/control.py put HELLO ti99_8/dsk1/HELLO
source/scripts/control.py get ti99_8/dsk1/HELLO
source/scripts/control.py ls ti99_8/dsk1
```

## Two ways to name a drive

A drive can be named as a disk drive, or straight through the Hexbus by its device number. Both reach the same files.

| Name | Meaning |
| --- | --- |
| `DSK1.NAME` - `DSK4.NAME` | The file NAME on that drive. |
| `DSK.VOLUME.NAME` | The file NAME on DSK1 : the volume name is ignored (there are no disks to look through). |
| `HEXBUS.101.NAME` - `HEXBUS.104.NAME` | The file NAME on the drive with that device number, directly : the 99/8's Hexbus DSR sends the request to device 101 - 104 without the disk names. `HEXBUS.100.NAME` is DSK1 too. |

So `DSK1.RAW` and `HEXBUS.101.RAW` are the same file, `ti99_8/dsk1/RAW`.

## Programs : SAVE, OLD, RUN

```
10 PRINT "LOADED AND RUN"
SAVE DSK1.PROG
NEW
OLD DSK1.PROG
LIST
RUN "DSK1.PROG"
```

`RUN "DSK1.PROG"` loads the program and runs it. Through the Hexbus directly :

```
SAVE HEXBUS.101.PROG
OLD HEXBUS.101.PROG
```

A program is saved as one PROGRAM file, read and written whole.

## Data files : OPEN, PRINT #, INPUT #, CLOSE

A file is DISPLAY (text) or INTERNAL (the TI's binary form), VARIABLE or FIXED length records, read in order (SEQUENTIAL, the default) or by record number (RELATIVE, FIXED only). With no options a file is DISPLAY, VARIABLE 80, SEQUENTIAL.

Writing text and reading it back, until the end of the file :

```
10 OPEN #1:"DSK1.SEQ",OUTPUT,DISPLAY,VARIABLE 80
20 FOR I=1 TO 3::PRINT #1:"LINE";I::NEXT I::CLOSE #1
30 OPEN #1:"DSK1.SEQ",INPUT,DISPLAY,VARIABLE 80
40 IF EOF(1) THEN 60
50 INPUT #1:A$::PRINT A$::GOTO 40
60 CLOSE #1
```

Records by number : a RELATIVE file, read and written in UPDATE mode, its records numbered from 0 :

```
10 OPEN #2:"DSK2.REL",RELATIVE,INTERNAL,UPDATE,FIXED 20
20 FOR I=0 TO 4::PRINT #2,REC I:I*10::NEXT I
30 INPUT #2,REC 3:X::PRINT "REC3";X
40 CLOSE #2
```

Through the Hexbus directly, and with a volume name :

```
10 OPEN #1:"HEXBUS.101.RAW",OUTPUT::PRINT #1:"VIA HEXBUS"::CLOSE #1
20 OPEN #1:"DSK.MYDISK.VOL",OUTPUT::PRINT #1:"VIA DSK."::CLOSE #1
30 OPEN #1:"HEXBUS.101.RAW",INPUT::INPUT #1:A$::CLOSE #1::PRINT A$
40 OPEN #1:"DSK1.VOL",INPUT::INPUT #1:A$::CLOSE #1::PRINT A$
```

The modes : INPUT (read), OUTPUT (a new file, replacing one of that name), UPDATE (read and write), APPEND (write at the end). An open file is held in memory and written to the storage when it is closed, or at a reset.

## Deleting

```
DELETE "DSK1.SEQ"
DELETE "HEXBUS.104.FOUR"
```

## The catalog : what is on a drive

There is no CAT command. The 99/8's Hexbus DSR has a catalog switch, `CA`, used through the Hexbus name : each line read is one file. It must be opened INPUT, DISPLAY, FIXED 80 (other options give I/O error 130), and reading past the last file gives error 130 too, so the program catches it :

```
10 ON ERROR 40
20 OPEN #1:"HEXBUS.CA.101",INPUT,DISPLAY,FIXED 80
30 LINPUT #1:A$::PRINT A$::GOTO 30
40 PRINT "END"
```

```
PROG       PROGRAM       2
TWO        DIS/VAR 80    2
ONE        INT/FIX 40    2
END
```

Each line : the name, the type (PROGRAM, or DIS / INT, FIX / VAR and the record length), the size in sectors (with the header's), and P if protected. `HEXBUS.CA.102` - `104` are the other drives.

## Disk images

A TI-99/4A's disk image can be a drive. Copy it to the storage as `ti99_8/dsk1.dsk` (to `dsk4.dsk`), and `DSK1` is that disk : its files can be opened, loaded, saved, deleted and listed, as above. The image is the usual sort, the disk's sectors in order (V9T9), of up to 1600 sectors.

- While the image is there, the drive's directory, `ti99_8/dsk1/`, isn't used. Take the image away, or rename it, to have the directory back.
- What BASIC saves is written to the image. If there isn't room on it, the disk isn't changed, and there is an I/O error.
- The p-System's disks are images too, with names in the same places (`pascal.md`). BASIC leaves those alone, and uses the directory.
- A 4A's program may not run on the 99/8, even though it loads.

## What is not here

- **The storage's other directories.** Only the four drives' directories can be reached from the TI : a file elsewhere on the SD card must be copied into `ti99_8/dskN/` (control.py, or on the PC a file manager).
- **Some disk images.** Those of more than 1600 sectors (400K), and those that are a dump of the tracks (PC99's) and not of the sectors.
- **Cassette.** The 99/8 has a cassette port ; it is not emulated.
- **Time.** A real HX5102 took its time ; these drives answer at once.
