#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      runtests.py
#       Purpose :   Tests the TI-99/8 emulator built for the PC.
#       Date :      25th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       runtests.py [-j n] [group ...]      All of them, or some : n at once (4)
#
#       cpu         The TMS9995's instructions (shared/parts/tms9995/test)
#       memory      The decoder and mapper (tests/memory)
#       vdp         The video chip's ports and masks (tests/vdp)
#       turtle      The p-System's assembler and linker, making TI's Turtlegraphics again
#       start       ROM0's start up : the map it loads, the top of memory it finds ; the title and the menu
#       basic       Extended BASIC II running a program typed in, and CALL SOUND's tone
#       carts       Four cartridges, if build/cartridges has them (scripts/convertcarts.py)
#       storage     Extended BASIC II saving, loading, writing and reading files, and their catalogue
#       speech      CALL SAY and SPGET, the frames spoken and the sound
#       pascal      The p-System : the 4A's compiler, editor and filer
#       control     control.py, with the emulator on the PC
#
#       The screen is read as text (-state's ROWnn), and its colours from -screenshot. It runs as fast as it can,
#       for a number of frames, so the results are the same each time. It needs the ROMs, in build/roms/ti99-8.
#
# *******************************************************************************************

import argparse, os, shutil, socket, struct, subprocess, sys, tempfile, time, wave
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SOURCE = os.path.join(ROOT, "source")
EMULATOR = os.path.join(ROOT, "build", "ti99_8")
ROMS = os.path.join(ROOT, "build", "roms")

class Results:
    """A group's : what it says, and how many failed."""
    def __init__(self):
        self.lines, self.failures = [], 0

    def check(self, name, ok, detail=""):
        self.lines.append("{0} {1}{2}".format("PASS" if ok else "FAIL", name, "" if ok or not detail else " : " + detail))
        self.failures += 0 if ok else 1

def storage(directory):
    """Make a directory the storage : it has the ROMs."""
    if not os.path.exists(os.path.join(directory, "systems","roms","ti99-8")):
        os.makedirs(os.path.join(directory, "systems","roms"), exist_ok=True)
        os.makedirs(os.path.join(directory, "software", "ti99-8"), exist_ok=True)
        os.symlink(os.path.join(ROMS, "ti99-8"), os.path.join(directory, "systems","roms","ti99-8"))
    return directory

def state(args, seconds=0.3, where=None, screenshot=None, sound=None):
    """Run the machine for so many of its seconds : the -state file as a dictionary (the rest of each line after its name)."""
    with tempfile.TemporaryDirectory() as tmp:
        name = os.path.join(tmp, "state.txt")
        extra = (["-screenshot", screenshot] if screenshot else []) + (["-sound", sound] if sound else [])
        subprocess.run([EMULATOR, "-headless", "-storage", storage(where or tmp), "-speed", "0", "-frames", str(int(seconds * 60)),
                        "-state", name] + extra + args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=120)
        if not os.path.exists(name):
            return {}
        return dict((line.rstrip("\n") + " ").split(" ", 1) for line in open(name) if line.strip())

def screen(s):
    """The screen's text, a line a row."""
    return "\n".join(s.get("ROW%02d" % i, "").rstrip() for i in range(24))

def read_ppm(name):
    """A PPM's pixel(x, y) -> (r, g, b)."""
    data = open(name, "rb").read()
    header, width = b"P6\n1280 720\n255\n", 1280
    assert data.startswith(header)
    return lambda x, y: tuple(data[len(header) + (y * width + x) * 3:][:3])

def read_wav(name):
    with wave.open(name) as w:
        return w.getframerate(), struct.unpack("<{0}h".format(w.getnframes()), w.readframes(w.getnframes()))

def make(r, title, *arguments):
    result = subprocess.run(["make", "-s", "-C"] + list(arguments), stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    report = result.stdout.decode(errors="replace").strip().split("\n")
    r.check(title + " (" + report[-1] + ")", result.returncode == 0, "\n".join(report[-10:]))
    return report

def test_cpu(r):
    make(r, "TMS9995 : instruction checks", os.path.join(SOURCE, "shared", "parts", "tms9995", "test"))

def test_memory(r):
    make(r, "memory : decoder and mapper checks", os.path.join(SOURCE, "tests", "memory"))

def test_vdp(r):
    make(r, "vdp : the video chip's ports and masks", os.path.join(SOURCE, "tests", "vdp"))

def test_turtle(r):
    directory = os.path.join(ROOT, "documents", "reference", "turtle")
    if not os.path.isdir(directory):
        r.lines.append("SKIP p-System assembler : documents/reference/turtle isn't here")
        return
    report = make(r, "p-System assembler and linker", directory, "clean", "check")
    r.check("p-System assembler and linker : Turtlegraphics built as TI's", sum("the same" in line for line in report) == 3)

POWER_UP_MAP = ["00FF0000", "00FF0000", "00000800", "00001800", "00FF4000", "00FF5000", "00FF6000", "00FF7000",
                "00FF0000", "00FF0000", "00002800", "00003800", "00004800", "00005800", "00006800", "00007800"]

def test_start(r):
    s = state([])
    s = {k: v.strip() for k, v in s.items()}
    r.check("start up : map file 0 loaded (ROM0 >0C0E)", [s.get("MAP%X" % i) for i in range(16)] == POWER_UP_MAP,
          str([s.get("MAP%X" % i) for i in range(16)]))
    r.check("start up : 4A mode", s.get("CRUS") == "1")
    top = s.get("SRAM420", "") + s.get("SRAM422", "")                                  # XOP 5's R8, R9 (WP >8410)
    r.check("start up : XOP 4,5 finds the top of memory, $030000", top == "00030000", top)
    s = {k: v.strip() for k, v in state(["-noexpansion"]).items()}
    top = s.get("SRAM420", "") + s.get("SRAM422", "")
    r.check("start up : -noexpansion, $010000", top == "00010000", top)

    with tempfile.TemporaryDirectory() as tmp:
        picture = os.path.join(tmp, "title.ppm")
        s = state([], 4, screenshot=picture)
        text = screen(s)
        r.check("title : TEXAS INSTRUMENTS COMPUTER", "TEXAS INSTRUMENTS" in text and "COMPUTER" in text, text)
        r.check("title : READY-PRESS ANY KEY TO BEGIN", "READY-PRESS ANY KEY TO BEGIN" in text, text)
        r.check("title : version 3.0", "TEXAS INSTRUMENTS  3.0" in text, text)
        if os.path.exists(picture):
            pixel = read_ppm(picture)
            r.check("title : cyan backdrop (colour 7)", pixel(172, 12) == (0x44, 0xEE, 0xFF), str(pixel(172, 12)))
            bars = [pixel(280 + 48 * i, 108) for i in range(16)]
            r.check("title : the colour bars, 14 colours (two repeat)", len(set(bars)) == 14 and (0x44, 0xEE, 0xFF) not in bars,
                  str(bars))
        else:
            r.check("title : screenshot made", False)
        s = state(["-50hz"], 4)
        r.check("title : -50hz (TMS9129)", "READY-PRESS ANY KEY TO BEGIN" in screen(s), screen(s))

    s = state(["-type", " \\p\\p"], 6)
    text = screen(s)
    r.check("menu : a key gives the menu", "FOR TI EXTENDED BASIC II" in text and "FOR P-SYSTEM" in text, text)

def test_basic(r):
    with tempfile.TemporaryDirectory() as tmp:
        wav = os.path.join(tmp, "sound.wav")
        program = "10 FOR I=1 TO 5\\n20 PRINT I*I;\\n30 NEXT I\\nRUN\\n\\p\\pCALL SOUND(4000,440,0)\\n"
        s = state(["-type", " \\p\\pa\\p\\p\\p" + program], 36, sound=wav)
        text = screen(s)
        r.check("Extended BASIC II : starts, 193529 bytes free", "TI EXTENDED BASIC II Ready" in text and
              "193529 Bytes free" in text, text)
        r.check("Extended BASIC II : the program typed in", ">20 PRINT I*I;" in text, text)
        r.check("Extended BASIC II : runs it", " 1  4  9  16  25" in text and "** DONE **" in text, text)
        r.check("sound : CALL SOUND(4000,440,0) : tone 0's divider $0FE", s.get("SOUND0", "").split()[:1] == ["0FE"],
              s.get("SOUND0", ""))
        if os.path.exists(wav):
            rate, samples = read_wav(wav)
            seconds = []                                                                # Each second's frequency.
            for start in range(0, len(samples) - rate, rate):
                part = samples[start:start + rate]
                if max(part) - min(part) > 1000:
                    seconds.append(sum(1 for a, b in zip(part, part[1:]) if a < 0 <= b))
            r.check("sound : 440Hz for 3 seconds", sum(1 for hz in seconds if 435 <= hz <= 445) >= 3, str(seconds))
        else:
            r.check("sound : WAV made", False)

CARTS = os.path.join(ROOT, "build", "cartridges")

def cartridge(start):
    """The .ti8 whose name starts so, or None."""
    names = sorted(n for n in os.listdir(CARTS) if n.startswith(start)) if os.path.isdir(CARTS) else []
    return os.path.join(CARTS, names[0]) if names else None

def test_carts(r):
    wumpus, defender, mini = cartridge("Hunt The Wumpus"), cartridge("Defender"), cartridge("Mini Memory")
    if wumpus and defender and mini:
        text = screen(state(["-cart", wumpus, "-type", " \\p\\p"], 6))
        r.check("cartridge : GROM, its programs in the menu", '[D] FOR "HUNT THE WUMPUS"' in text, text)
        text = screen(state(["-cart", wumpus, "-type", " \\p\\pd\\p\\p\\p\\p "], 14))
        r.check("cartridge : GROM, runs", "HUNT@THE@WUMPUS" in text and "EASY@MAZE" in text, text)
        text = screen(state(["-cart", defender, "-type", " \\p\\p"], 6))
        r.check("cartridge : ROM only, in the menu (ROM >6000 header)", "[D] FOR DEFENDER" in text, text)
        text = screen(state(["-cart", defender, "-type", " \\p\\pd\\p\\p\\p\\p\\p"], 16))
        r.check("cartridge : ROM, banked, runs", "PRESS FIRE TO START" in text, text)
        text = screen(state(["-cart", mini, "-type", " \\p\\pd\\p\\p\\p\\p \\p\\pm7000\\n\\p12\\n\\p.\\n\\pm7000\\n\\p"], 26))
        r.check("cartridge : Mini Memory's RAM at >7000", "M7000 =12" in text, text)
    else:
        r.lines.append("SKIP cartridges : none in build/cartridges (scripts/convertcarts.py)")

def basic(where, typed, seconds):
    """Extended BASIC II with typed typed in, on the storage given : the screen."""
    return screen(state(["-type", " \\p\\pa\\p\\p\\p" + typed], seconds, where))

def test_storage(r):
    with tempfile.TemporaryDirectory() as tmp:
        program = ('10 OPEN #1:"DSK1.SEQ",OUTPUT,DISPLAY,VARIABLE 80\\n'
                   '20 FOR I=1 TO 3::PRINT #1:"LINE";I::NEXT I::CLOSE #1\\n'
                   '30 OPEN #1:"DSK1.SEQ",INPUT,DISPLAY,VARIABLE 80\\n'
                   '40 IF EOF(1) THEN 60\\n'
                   '50 INPUT #1:A$::PRINT A$::GOTO 40\\n'
                   '60 CLOSE #1\\n'
                   '70 OPEN #2:"DSK2.REL",RELATIVE,INTERNAL,UPDATE,FIXED 20\\n'
                   '80 FOR I=0 TO 4::PRINT #2,REC I:I*10::NEXT I\\n'
                   '90 INPUT #2,REC 3:X::PRINT "REC3";X::CLOSE #2\\n'
                   '100 OPEN #1:"DSK1.GONE",OUTPUT::CLOSE #1::DELETE "DSK1.GONE"\\n'
                   'RUN\\n\\p\\pSAVE DSK1.FILES\\n\\p\\p')
        text = basic(tmp, program, 160)
        r.check("storage : a DISPLAY VARIABLE file written and read", "LINE 1\nLINE 2\nLINE 3" in
              "\n".join(line.strip() for line in text.split("\n")), text)
        r.check("storage : a RELATIVE INTERNAL FIXED file", "REC3 30" in text, text)
        dsk1, dsk2 = os.path.join(tmp, "software", "ti99-8", "dsk1"), os.path.join(tmp, "software", "ti99-8", "dsk2")
        files = sorted(os.listdir(dsk1)) if os.path.isdir(dsk1) else []
        r.check("storage : DSK1 is /software/ti99-8/dsk1, DELETE", files == ["FILES", "SEQ"], str(files))
        header = open(os.path.join(dsk1, "FILES"), "rb").read(16) if "FILES" in files else b""
        r.check("storage : SAVE makes a TIFILES PROGRAM file", header[:8] == b"\x07TIFILES" and header[10] & 1 == 1,
              header.hex())
        rel = os.path.join(dsk2, "REL")
        header = open(rel, "rb").read(16) if os.path.exists(rel) else b""
        r.check("storage : DSK2 : INT/FIX 20, 5 records", header[:8] == b"\x07TIFILES" and header[10] == 0x02 and
              header[13] == 20 and header[14] == 5, header.hex())
        text = basic(tmp, "OLD DSK1.FILES\\n\\p\\pLIST 100\\n", 80)
        r.check("storage : OLD", '>LIST 100' in text and '100 OPEN #1:"DSK1.GONE",OUTP' in text, text)
        catalog = ('10 ON ERROR 40\\n20 OPEN #1:"HEXBUS.CA.101",INPUT,DISPLAY,FIXED 80\\n'
                   '30 LINPUT #1:A$::PRINT A$::GOTO 30\\n40 PRINT "END"\\nRUN\\n')
        text = basic(tmp, catalog, 100)
        lines = [line.strip() for line in text.split("\n")]
        r.check("storage : the catalog (HEXBUS.CA.101)", any(l.startswith("FILES      PROGRAM ") for l in lines) and
              "SEQ        DIS/VAR 80    2" in lines and "END" in lines, text)

XDM99 = os.path.join(ROOT, "documents", "reference", "rom-source", "build", "xdt99", "xdm99.py")

def test_images(r):
    """Files on a 4A's disk image. xdm99 (of xdt99) makes the disk, and says if it is still good."""
    if not os.path.exists(XDM99):
        r.lines.append("SKIP disk images : xdt99 isn't in documents/reference/rom-source")
        return
    def xdm(*args):
        p = subprocess.run([sys.executable, XDM99] + list(args), capture_output=True, text=True, cwd=tmp)
        return p.stdout + p.stderr
    with tempfile.TemporaryDirectory() as tmp:
        os.makedirs(os.path.join(tmp, "software", "ti99-8"), exist_ok=True)
        disk = os.path.join(tmp, "software", "ti99-8", "dsk1.dsk")
        note = os.path.join(tmp, "note.txt")
        open(note, "w").write("FROM THE PC\nSECOND LINE\n")
        big = os.path.join(tmp, "big.txt")
        open(big, "w").write("".join("RECORD {0} OF A LONGER FILE\n".format(i) for i in range(100)))
        xdm("-X", "SSSD", disk, "-n", "TEST")
        xdm(disk, "-a", note, "-n", "A/NOTE", "-f", "DIS/VAR80")
        xdm(disk, "-a", big, "-n", "BIG", "-f", "DIS/VAR80")
        xdm(disk, "-a", note, "-n", "ZLAST", "-f", "DIS/VAR80")
        program = ('10 OPEN #1:"DSK1.A/NOTE",INPUT\\n'
                   '20 INPUT #1:A$::PRINT A$::INPUT #1:A$::PRINT A$::CLOSE #1\\n'
                   '30 DELETE "DSK1.A/NOTE"\\n'
                   '40 OPEN #1:"DSK1.OUT",OUTPUT\\n'
                   '50 FOR I=1 TO 40::PRINT #1:"WRITTEN BY THE TI";I::NEXT I::CLOSE #1\\n'
                   '60 OPEN #2:"DSK1.REL",RELATIVE,INTERNAL,UPDATE,FIXED 20\\n'
                   '70 FOR I=0 TO 4::PRINT #2,REC I:I*10::NEXT I\\n'
                   '80 INPUT #2,REC 3:X::PRINT "REC3";X::CLOSE #2\\n'
                   'RUN\\n\\p\\p\\p\\p\\p\\p\\p\\pSAVE DSK1.PROG\\n\\p\\p')
        text = basic(tmp, program, 160)
        r.check("images : a file from the PC, read", "FROM THE PC" in text and "SECOND LINE" in text, text)
        r.check("images : a RELATIVE file", "REC3 30" in text, text)
        info = xdm(disk, "-i")
        names = [line.split()[0] for line in info.split("\n")[2:] if line.strip()]
        r.check("images : xdm99 sees the right files", names == ["BIG", "OUT", "PROG", "REL", "ZLAST"], info)
        r.check("images : xdm99 finds nothing wrong", "rror" not in info and "arning" not in info, info)
        out = xdm(disk, "-p", "OUT")
        r.check("images : what the TI wrote", [l.strip() for l in out.split("\n") if l.strip()] ==
                ["WRITTEN BY THE TI {0}".format(i) for i in range(1, 41)], out[:300])
        r.check("images : the others aren't changed", xdm(disk, "-p", "BIG").strip() == open(big).read().strip() and
                "SECOND LINE" in xdm(disk, "-p", "ZLAST"))
        r.check("images : nothing in a directory", not os.path.exists(os.path.join(tmp, "software", "ti99-8", "dsk1")))
        text = basic(tmp, "OLD DSK1.PROG\\n\\p\\pLIST 40\\n", 80)
        r.check("images : OLD", '40 OPEN #1:"DSK1.OUT",OUTPUT' in text, text)
        text = basic(tmp, '10 ON ERROR 40\\n20 OPEN #1:"HEXBUS.CA.101",INPUT,DISPLAY,FIXED 80\\n'
                     '30 LINPUT #1:A$::PRINT A$::GOTO 30\\n40 PRINT "END"\\nRUN\\n', 100)
        lines = [line.strip() for line in text.split("\n")]
        r.check("images : the catalog", any(l.startswith("PROG       PROGRAM ") for l in lines) and
                "REL        INT/FIX 20    2" in lines and "END" in lines, text)

def test_speech(r):
    with tempfile.TemporaryDirectory() as tmp:
        s = state(["-type", ' \\p\\pa\\p\\p\\pCALL SAY("HELLO")\\n\\p\\p'
                   'CALL SPGET("HELLO",A$)::PRINT LEN(A$)::CALL SAY(,A$)\\n\\p\\p'], 140, tmp)
        frames = s.get("SPEECH", "").split()
        r.check("speech : SAY and SPGET / SAY, 25 frames each, then quiet", frames == ["0", "50"], str(frames))
        r.check("speech : SPGET's string, 90 bytes", "90" in [line.strip() for line in screen(s).split("\n")], screen(s))
        wav = os.path.join(tmp, "say.wav")
        state(["-type", ' \\p\\pa\\p\\p\\pCALL SAY("HELLO")\\n'], 15, sound=wav)
        if os.path.exists(wav):
            rate, samples = read_wav(wav)
            tail = samples[int(rate * 11):]                                           # (After the beeps.)
            loud = [i for i, v in enumerate(tail) if abs(v) > 500]
            seconds = (loud[-1] - loud[0]) / rate if loud else 0
            r.check("speech : HELLO heard, 0.3-0.7s", 0.3 < seconds < 0.7, "{0:.2f}s".format(seconds))
        else:
            r.check("speech : -wav made", False)

PASCAL = os.path.join(ROOT, "documents", "reference", "ucsd pascal")
UCSDDISK = os.path.join(SOURCE, "scripts", "ucsddisk.py")

def psystem(where, typed, seconds):
    """The p-System booted (-boot b), with typed typed in : the screen."""
    return screen(state(["-boot", "b", "-type", "\\p" * 9 + typed], seconds, where))

def test_pascal(r):
    if not os.path.isdir(PASCAL):
        r.lines.append("SKIP p-System : the 4A's disks aren't in documents/reference/ucsd pascal")
        return
    with tempfile.TemporaryDirectory() as tmp:
        os.makedirs(os.path.join(tmp, "software", "ti99-8"), exist_ok=True)
        dsk1, dsk2 = os.path.join(tmp, "software", "ti99-8", "dsk1.dsk"), os.path.join(tmp, "software", "ti99-8", "dsk2.dsk")
        open(dsk1, "wb").write(open(os.path.join(PASCAL, "EDT-FIL.DSK"), "rb").read())
        open(dsk2, "wb").write(open(os.path.join(PASCAL, "COMPILER.DSK"), "rb").read())
        source = os.path.join(tmp, "hello.txt")
        open(source, "w").write("PROGRAM HELLO;\nVAR I : INTEGER;\nBEGIN\n  FOR I := 1 TO 3 DO\n"
                                "    WRITELN('PASCAL ON THE 99/8 ', I)\nEND.\n")
        subprocess.run([sys.executable, UCSDDISK, dsk1, "put", source, "HELLO.TEXT"], check=True)
        text = psystem(tmp, "", 120)
        r.check("p-System : IV.12's command line", "Command: E(dit, R(un, F(ile,? [IV.12 B]" in text or
              "Command: G(o, S(et date,? [IV.12 B]" in text, text)
        text = psystem(tmp, "G\\p\\pE\\p\\p\\p\\p#5\\n\\p\\p\\p", 200)
        r.check("p-System : #5 (DSK2) listed", "LIST OF FILES ON VOLUME COMPILR:" in text and
              "SYSTEM.COMPILER  99" in text, text)
        text = psystem(tmp, "F\\p\\p\\p\\p\\p\\p", 200)
        r.check("p-System : the 4A's Filer (#4:SYSTEM.FILER)", "Filer: G(et, S(ave, W(hat,?" in text, text)
        text = psystem(tmp, "C\\p\\p\\p\\p\\p#4:HELLO\\n\\p\\p#4:HELLO\\n" + "\\p" * 20, 500)
        r.check("p-System : HELLO compiled by the 4A's compiler", "5      lines compiled" in text, text)
        listing = subprocess.run([sys.executable, UCSDDISK, dsk1, "ls"], capture_output=True, text=True).stdout
        r.check("p-System : HELLO.CODE written to #4 (DSK1)", "HELLO.CODE" in listing, listing)
        text = psystem(tmp, "X\\p\\p#4:HELLO\\n" + "\\p" * 8, 350)
        lines = [line.strip() for line in text.split("\n")]
        r.check("p-System : HELLO run", all("PASCAL ON THE 99/8 {0}".format(i) in lines for i in (1, 2, 3)), text)
        text = psystem(tmp, "E\\p\\p\\p\\p\\n\\p\\p\\pI\\pPROGRAM T;BEGIN WRITELN(6*7) END.\\cC\\p\\pQ\\p\\pW\\p\\p#4:T\\n" +
                       "\\p" * 5 + "E" + "\\p" * 5 + "C\\p\\p\\p#4:T\\n\\p\\p#4:T\\n" + "\\p" * 16 + "X\\p\\p#4:T\\n" + "\\p" * 5, 900)
        r.check("p-System : typed in the Editor (CTRL C), written, compiled, run", "42" in
              [line.strip() for line in text.split("\n")], text)

def test_control(r):
    carts = [cartridge("Defender")]
    with socket.socket() as s:                                                      # A port that is free
        s.bind(("localhost", 0))
        port = str(s.getsockname()[1])
    def control(*words):
        """control.py <words> : its output (raises if it fails)."""
        return subprocess.run([sys.executable, os.path.join(SOURCE, "scripts", "control.py"), "--port", "tcp:localhost:" + port] +
                              list(words), stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=60, check=True).stdout.decode()
    with tempfile.TemporaryDirectory() as tmp:
        load = os.path.join(tmp, "load.bin")
        with open(load, "wb") as f:
            f.write(bytes([0x12, 0x34, 0x56, 0x78]))
        emulator = subprocess.Popen([EMULATOR, "-headless", "-control", port, "-storage", storage(tmp),
                                     "-ram", load + "@01F000"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        try:
            for attempt in range(50):                                               # Until it listens
                try:
                    socket.create_connection(("localhost", int(port)), timeout=1).close()
                    break
                except OSError:
                    time.sleep(0.1)
            control("pause")
            out = control("peek", "real", "01F000", "4")
            r.check("-ram : in physical RAM at $01F000", "1F000  12 34 56 78" in out, out)
            local, back = os.path.join(tmp, "local.bin"), os.path.join(tmp, "back.bin")
            data = bytes(range(256)) * 40                                           # Three WRITEs.
            with open(local, "wb") as f:
                f.write(data)
            control("put", local, "sent.bin")
            r.check("control : put", open(os.path.join(tmp, "sent.bin"), "rb").read() == data)
            control("get", "sent.bin", back)
            r.check("control : get", open(back, "rb").read() == data)
            r.check("control : ls", "sent.bin" in control("ls"))
            control("run", "240")
            control("resume")
            control("key", "space")
            control("run", "120")
            r.check("control : key, screen", "FOR TI EXTENDED BASIC II" in control("screen"), control("screen"))
            control("speed", "0")
            control("resume")
            control("type", "a\\p\\p\\p10 PRINT 6*7\\nRUN\\n\\p")
            r.check("control : type", "42" in [line.strip() for line in control("screen").split("\n")], control("screen"))
            control("pause")
            control("poke", "8300", "AB", "CD")
            r.check("control : poke, peek", "8300  AB CD" in control("peek", "8300", "2"))
            control("poke", "real", "012345", "5A")
            r.check("control : poke real, peek real", "12345  5A" in control("peek", "real", "012345", "1"))
            r.check("control : regs", "PC=" in control("regs") and "R15=" in control("regs"))
            control("regs", "r7=1234")
            r.check("control : a register changed", "R7=1234" in control("regs"), control("regs"))
            control("key", "print")
            r.check("menu : Print Screen opens it", "Cartridge" in control("menu"))
            control("key", "esc")
            r.check("menu : Escape closes it", "shut" in control("menu"))
            shot = os.path.join(tmp, "shot.ppm")
            control("shot", shot)
            r.check("control : shot", read_ppm(shot)(640, 360) != (0, 0, 0))
            control("resume")
            control("boot", "b")
            control("run", "900")
            r.check("control : boot b (the p-System)", "Command:" in control("screen"),
                    control("screen"))
            if carts[0]:
                control("try", carts[0])
                r.check("control : try, cart", "try." in control("cart"))
                control("resume")
                control("boot", "d")
                control("run", "240")
                r.check("control : the cartridge started", "ONE PLAYER EASY" in control("screen"), control("screen"))
                control("cart", "-")
                r.check("control : cart, taken out", "nothing" in control("cart"))
        except subprocess.CalledProcessError as e:
            r.check("control : " + " ".join(e.cmd[4:]), False, e.stdout.decode())
        finally:
            emulator.kill()
            emulator.wait()

GROUPS = { "cpu":test_cpu, "memory":test_memory, "vdp":test_vdp, "turtle":test_turtle, "start":test_start,
           "basic":test_basic, "carts":test_carts, "storage":test_storage, "images":test_images, "speech":test_speech, "pascal":test_pascal, "control":test_control }

def Main():
    parser = argparse.ArgumentParser(description="Tests the TI-99/8 emulator built for the PC.")
    parser.add_argument("-j", type=int, default=4, help="groups at once")
    parser.add_argument("group", nargs="*", help=" ".join(GROUPS))
    args = parser.parse_args()
    if not os.path.isdir(os.path.join(ROMS, "ti99-8")):
        print("The ROMs aren't in build/roms/ti99-8 : see documents/roms.md")
        return 1
    failures = 0
    with ThreadPoolExecutor(args.j) as pool:
        def one(name):
            r = Results()
            try:
                GROUPS[name](r)
            except Exception as e:
                r.check(name, False, repr(e))
            return r
        for r in pool.map(one, args.group or list(GROUPS)):
            print("\n".join(r.lines), flush=True)
            failures += r.failures
    print("{0} failed".format(failures) if failures else "All passed")
    return 1 if failures else 0

if __name__ == "__main__":
    sys.exit(Main())
