# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      test.py
#       Purpose :   The checks : runs the PC emulator headless and checks what it makes.
#       Date :      18th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       make test (at the top) builds the emulator and runs this. Each check prints PASS or
#       FAIL ; the exit code is the number that failed.
#
#       Stage 2 (the CPU) : the TMS9995 instruction checks (machine/library/tms9995/test).
#       Stage 4 (the memory) : the decoder and mapper checks (machine/apps/ti99_8/test), and
#       ROM0's start up : the map it loads, the top of memory it finds.
#       Stages 5-9 (the 9901 and keyboard, the VDP, the GROMs, the sound, the start up) : the
#       title screen, the menu, Extended BASIC II running a program typed in (-type), and
#       CALL SOUND's tone. The screen is read as text (-state's ROWnn) and its colours from
#       -screenshot.
#       Stage 12 (the storage) : Extended BASIC II saving, loading, writing and reading files on
#       the Hexbus drives, and their catalog.
#       Stage 13 (speech) : CALL SAY and SPGET, the frames spoken and the sound.
#
# *******************************************************************************************

import os, struct, subprocess, sys, tempfile, wave

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EMULATOR = os.path.join(ROOT, "build", "ti99_8")
failures = 0

def check(name, ok, detail=""):
    global failures
    print("{0} {1}{2}".format("PASS" if ok else "FAIL", name, "" if ok or not detail else " : " + detail))
    if not ok:
        failures += 1

def run(args, ms=1500):
    """Run the emulator headless for ms milliseconds with the options given."""
    return subprocess.run([EMULATOR, "-headless", "-time", str(ms)] + args,
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=max(60, ms // 1000 + 30))

def read_bmp(name):
    """A 24 or 32 bit BMP as (width, height, pixel(x, y) -> (r, g, b)), top line y = 0."""
    data = open(name, "rb").read()
    offset, = struct.unpack_from("<I", data, 10)
    width, height, _, bits = struct.unpack_from("<iiHH", data, 18)
    bpp = bits // 8
    stride = (width * bpp + 3) & ~3
    top_down = height < 0
    height = abs(height)
    def pixel(x, y):
        row = y if top_down else height - 1 - y
        p = offset + row * stride + x * bpp
        return (data[p + 2], data[p + 1], data[p])
    return width, height, pixel

def frequency(name):
    """The frequency of the sound in a WAV file (zero crossings), and its length in seconds."""
    with wave.open(name) as w:
        rate, channels, frames = w.getframerate(), w.getnchannels(), w.getnframes()
        samples = struct.unpack("<{0}h".format(frames * channels), w.readframes(frames))[::channels]
    loud = [i for i, s in enumerate(samples) if abs(s) > 1000]
    if not loud:
        return 0, 0
    part = samples[loud[0]:loud[-1] + 1]
    rises = sum(1 for a, b in zip(part, part[1:]) if a < 0 <= b)
    seconds = len(part) / rate
    return rises / seconds, seconds

cpu = subprocess.run(["make", "-s", "-C", os.path.join(ROOT, "machine", "library", "tms9995", "test")],
                     stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
report = cpu.stdout.decode(errors="replace").strip().split("\n")
check("TMS9995 : instruction checks (" + report[-1] + ")", cpu.returncode == 0, "\n".join(report[-10:]))

memory = subprocess.run(["make", "-s", "-C", os.path.join(ROOT, "machine", "apps", "ti99_8", "test")],
                        stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
report = memory.stdout.decode(errors="replace").strip().split("\n")
check("memory : decoder and mapper checks (" + report[-1] + ")", memory.returncode == 0, "\n".join(report[-10:]))

turtle = subprocess.run(["make", "-s", "-C", os.path.join(ROOT, "documents", "turtle"), "clean", "check"],
                        stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
report = turtle.stdout.decode(errors="replace").strip().split("\n")
check("p-System assembler and linker : Turtlegraphics built as TI's", turtle.returncode == 0 and
      sum("the same" in r for r in report) == 3, "\n".join(report[-10:]))

def state(args, ms=300, screenshot=None, wav=None):
    """Run the machine (0.3s : the start up) ; the -state file as a dictionary (the rest of each line after its name)."""
    with tempfile.TemporaryDirectory() as tmp:
        name = os.path.join(tmp, "state.txt")
        extra = (["-screenshot", screenshot] if screenshot else []) + (["-wav", wav] if wav else [])
        run(["-state", name] + extra + args, ms)
        if not os.path.exists(name):
            return {}
        return dict((line.rstrip("\n") + " ").split(" ", 1) for line in open(name) if line.strip())

def screen(s):
    """The screen's text, a line a row."""
    return "\n".join(s.get("ROW%02d" % i, "").rstrip() for i in range(24))

POWER_UP_MAP = ["00FF0000", "00FF0000", "00000800", "00001800", "00FF4000", "00FF5000", "00FF6000", "00FF7000",
                "00FF0000", "00FF0000", "00002800", "00003800", "00004800", "00005800", "00006800", "00007800"]
s = state([])
s = {k: v.strip() for k, v in s.items()}
check("start up : map file 0 loaded (ROM0 >0C0E)", [s.get("MAP%X" % i) for i in range(16)] == POWER_UP_MAP,
      str([s.get("MAP%X" % i) for i in range(16)]))
check("start up : 4A mode", s.get("CRUS") == "1")
top = s.get("SRAM420", "") + s.get("SRAM422", "")                                  # XOP 5's R8, R9 (WP >8410)
check("start up : XOP 4,5 finds the top of memory, $030000", top == "00030000", top)
s = {k: v.strip() for k, v in state(["-noexpansion"]).items()}
top = s.get("SRAM420", "") + s.get("SRAM422", "")
check("start up : -noexpansion, $010000", top == "00010000", top)

with tempfile.TemporaryDirectory() as tmp:
    bmp = os.path.join(tmp, "title.bmp")
    s = state([], 4000, screenshot=bmp)
    text = screen(s)
    check("title : TEXAS INSTRUMENTS COMPUTER", "TEXAS INSTRUMENTS" in text and "COMPUTER" in text, text)
    check("title : READY-PRESS ANY KEY TO BEGIN", "READY-PRESS ANY KEY TO BEGIN" in text, text)
    check("title : version 3.0", "TEXAS INSTRUMENTS  3.0" in text, text)
    if os.path.exists(bmp):
        width, height, pixel = read_bmp(bmp)
        check("title : cyan backdrop (colour 7)", pixel(4, 4) == (0x44, 0xEE, 0xFF), str(pixel(4, 4)))
        bars = [pixel(64 + 32 * i + 16, 72) for i in range(16)]
        check("title : the colour bars, 14 colours (two repeat)", len(set(bars)) == 14 and (0x44, 0xEE, 0xFF) not in bars,
              str(bars))
    else:
        check("title : screenshot made", False)
    s = state(["-50hz"], 4000)
    check("title : -50hz (TMS9129)", "READY-PRESS ANY KEY TO BEGIN" in screen(s), screen(s))

s = state(["-type", " \\p\\p"], 6000)
text = screen(s)
check("menu : a key gives the menu", "FOR TI EXTENDED BASIC II" in text and "FOR P-SYSTEM" in text, text)

with tempfile.TemporaryDirectory() as tmp:
    wav = os.path.join(tmp, "sound.wav")
    program = "10 FOR I=1 TO 5\\n20 PRINT I*I;\\n30 NEXT I\\nRUN\\n\\p\\pCALL SOUND(4000,440,0)\\n"
    s = state(["-type", " \\p\\pa\\p\\p\\p" + program], 36000, wav=wav)
    text = screen(s)
    check("Extended BASIC II : starts, 193529 bytes free", "TI EXTENDED BASIC II Ready" in text and
          "193529 Bytes free" in text, text)
    check("Extended BASIC II : the program typed in", ">20 PRINT I*I;" in text, text)
    check("Extended BASIC II : runs it", " 1  4  9  16  25" in text and "** DONE **" in text, text)
    check("sound : CALL SOUND(4000,440,0) : tone 0's divider $0FE", s.get("SOUND0", "").split()[:1] == ["0FE"],
          s.get("SOUND0", ""))
    if os.path.exists(wav):
        with wave.open(wav) as w:
            rate, channels, frames = w.getframerate(), w.getnchannels(), w.getnframes()
            samples = struct.unpack("<{0}h".format(frames * channels), w.readframes(frames))[::channels]
        seconds = []                                                                # Each second's frequency.
        for start in range(0, len(samples) - rate, rate):
            part = samples[start:start + rate]
            if max(part) - min(part) > 1000:
                seconds.append(sum(1 for a, b in zip(part, part[1:]) if a < 0 <= b))
        check("sound : 440Hz for 3 seconds", sum(1 for hz in seconds if 435 <= hz <= 445) >= 3, str(seconds))
    else:
        check("sound : WAV made", False)

#
#       Cartridges : the .ti8 files convertcarts.py makes in build/cartridges (the 4A dumps are
#       not in the repository : skipped without them).
#
CARTS = os.path.join(ROOT, "build", "cartridges")

def cartridge(start):
    """The .ti8 whose name starts so, or None."""
    names = sorted(n for n in os.listdir(CARTS) if n.startswith(start)) if os.path.isdir(CARTS) else []
    return os.path.join(CARTS, names[0]) if names else None

wumpus, defender, mini = cartridge("Hunt The Wumpus"), cartridge("Defender"), cartridge("Mini Memory")
if wumpus and defender and mini:
    text = screen(state(["-cart", wumpus, "-type", " \\p\\p"], 6000))
    check("cartridge : GROM, its programs in the menu", '[D] FOR "HUNT THE WUMPUS"' in text, text)
    text = screen(state(["-cart", wumpus, "-type", " \\p\\pd\\p\\p\\p\\p "], 14000))
    check("cartridge : GROM, runs", "HUNT@THE@WUMPUS" in text and "EASY@MAZE" in text, text)
    text = screen(state(["-cart", defender, "-type", " \\p\\p"], 6000))
    check("cartridge : ROM only, in the menu (ROM >6000 header)", "[D] FOR DEFENDER" in text, text)
    text = screen(state(["-cart", defender, "-type", " \\p\\pd\\p\\p\\p\\p\\p"], 16000))
    check("cartridge : ROM, banked, runs", "PRESS FIRE TO START" in text, text)
    text = screen(state(["-cart", mini, "-type", " \\p\\pd\\p\\p\\p\\p \\p\\pm7000\\n\\p12\\n\\p.\\n\\pm7000\\n\\p"], 26000))
    check("cartridge : Mini Memory's RAM at >7000", "M7000 =12" in text, text)
else:
    print("SKIP cartridges : none in build/cartridges (scripts/convertcarts.py)")

#
#       Storage (stage 12) : the Hexbus drives (drive.c), DSK1-DSK4 as ti99_8/dskN on the
#       storage. Extended BASIC II at 10 times the speed (-speed 1000), so the typing is quick.
#
def basic(storage, typed, ms):
    """Extended BASIC II with typed typed in, on the storage given : the screen."""
    return screen(state(["-storage", storage, "-speed", "1000", "-type", " \\p\\pa\\p\\p\\p" + typed], ms))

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
    text = basic(tmp, program, 16000)
    check("storage : a DISPLAY VARIABLE file written and read", "LINE 1\nLINE 2\nLINE 3" in
          "\n".join(line.strip() for line in text.split("\n")), text)
    check("storage : a RELATIVE INTERNAL FIXED file", "REC3 30" in text, text)
    dsk1, dsk2 = os.path.join(tmp, "ti99_8", "dsk1"), os.path.join(tmp, "ti99_8", "dsk2")
    files = sorted(os.listdir(dsk1)) if os.path.isdir(dsk1) else []
    check("storage : DSK1 is ti99_8/dsk1, DELETE", files == ["FILES", "SEQ"], str(files))
    header = open(os.path.join(dsk1, "FILES"), "rb").read(16) if "FILES" in files else b""
    check("storage : SAVE makes a TIFILES PROGRAM file", header[:8] == b"\x07TIFILES" and header[10] & 1 == 1,
          header.hex())
    rel = os.path.join(dsk2, "REL")
    header = open(rel, "rb").read(16) if os.path.exists(rel) else b""
    check("storage : DSK2 : INT/FIX 20, 5 records", header[:8] == b"\x07TIFILES" and header[10] == 0x02 and
          header[13] == 20 and header[14] == 5, header.hex())
    text = basic(tmp, "OLD DSK1.FILES\\n\\p\\pLIST 100\\n", 8000)
    check("storage : OLD", '>LIST 100' in text and '100 OPEN #1:"DSK1.GONE",OUTP' in text, text)
    catalog = ('10 ON ERROR 40\\n20 OPEN #1:"HEXBUS.CA.101",INPUT,DISPLAY,FIXED 80\\n'
               '30 LINPUT #1:A$::PRINT A$::GOTO 30\\n40 PRINT "END"\\nRUN\\n')
    text = basic(tmp, catalog, 10000)
    lines = [line.strip() for line in text.split("\n")]
    check("storage : the catalog (HEXBUS.CA.101)", any(l.startswith("FILES      PROGRAM ") for l in lines) and
          "SEQ        DIS/VAR 80    2" in lines and "END" in lines, text)

#
#       Speech (stage 13) : CALL SAY from the speech ROM (Speak), and SPGET's data through
#       the FIFO (Speak External) : HELLO is 25 frames each way. Then at the real speed, the
#       speech heard in the sound (-wav).
#
with tempfile.TemporaryDirectory() as tmp:
    s = state(["-storage", tmp, "-speed", "1000", "-type", ' \\p\\pa\\p\\p\\pCALL SAY("HELLO")\\n\\p\\p'
               'CALL SPGET("HELLO",A$)::PRINT LEN(A$)::CALL SAY(,A$)\\n\\p\\p'], 14000)
    frames = s.get("SPEECH", "").split()
    check("speech : SAY and SPGET / SAY, 25 frames each, then quiet", frames == ["0", "50"], str(frames))
    check("speech : SPGET's string, 90 bytes", "90" in [line.strip() for line in screen(s).split("\n")], screen(s))
    wav = os.path.join(tmp, "say.wav")
    state(["-type", ' \\p\\pa\\p\\p\\pCALL SAY("HELLO")\\n'], 15000, wav=wav)
    if os.path.exists(wav):
        with wave.open(wav) as w:
            rate, channels, count = w.getframerate(), w.getnchannels(), w.getnframes()
            samples = struct.unpack("<{0}h".format(count * channels), w.readframes(count))[::channels]
        tail = samples[int(rate * 11):]                                           # (After the beeps.)
        loud = [i for i, v in enumerate(tail) if abs(v) > 500]
        seconds = (loud[-1] - loud[0]) / rate if loud else 0
        check("speech : HELLO heard, 0.3-0.7s", 0.3 < seconds < 0.7, "{0:.2f}s".format(seconds))
    else:
        check("speech : -wav made", False)

#
#       The p-System (stage 16) : the built in IV.12 from the menu ([B]), with the 4A's IV.0
#       disks (documents/ucsd pascal) as DSK1 (#4, EDT-FIL with HELLO.TEXT put on it by
#       scripts/ucsddisk.py) and DSK2 (#5, COMPILER), read and written by sector (drive.c $12
#       and $13). The compiler compiles HELLO to #4:HELLO.CODE, and X(ecute runs it.
#
PASCAL = os.path.join(ROOT, "documents", "ucsd pascal")
UCSDDISK = os.path.join(ROOT, "scripts", "ucsddisk.py")
def psystem(storage, typed, ms):
    """The p-System booted (-boot b), with typed typed in : the screen."""
    return screen(state(["-storage", storage, "-speed", "1000", "-boot", "b", "-type", "\\p" * 9 + typed], ms))

with tempfile.TemporaryDirectory() as tmp:
    os.makedirs(os.path.join(tmp, "ti99_8"))
    dsk1, dsk2 = os.path.join(tmp, "ti99_8", "dsk1.dsk"), os.path.join(tmp, "ti99_8", "dsk2.dsk")
    open(dsk1, "wb").write(open(os.path.join(PASCAL, "EDT-FIL.DSK"), "rb").read())
    open(dsk2, "wb").write(open(os.path.join(PASCAL, "COMPILER.DSK"), "rb").read())
    source = os.path.join(tmp, "hello.txt")
    open(source, "w").write("PROGRAM HELLO;\nVAR I : INTEGER;\nBEGIN\n  FOR I := 1 TO 3 DO\n"
                            "    WRITELN('PASCAL ON THE 99/8 ', I)\nEND.\n")
    subprocess.run([sys.executable, UCSDDISK, dsk1, "put", source, "HELLO.TEXT"], check=True)
    text = psystem(tmp, "", 12000)
    check("p-System : IV.12's command line", "Command: E(dit, R(un, F(ile,? [IV.12 B]" in text or
          "Command: G(o, S(et date,? [IV.12 B]" in text, text)
    text = psystem(tmp, "G\\p\\pE\\p\\p\\p\\p#5\\n\\p\\p\\p", 20000)
    check("p-System : #5 (DSK2) listed", "LIST OF FILES ON VOLUME COMPILR:" in text and
          "SYSTEM.COMPILER  99" in text, text)
    text = psystem(tmp, "F\\p\\p\\p\\p\\p\\p", 20000)
    check("p-System : the 4A's Filer (#4:SYSTEM.FILER)", "Filer: G(et, S(ave, W(hat,?" in text, text)
    text = psystem(tmp, "C\\p\\p\\p\\p\\p#4:HELLO\\n\\p\\p#4:HELLO\\n" + "\\p" * 20, 50000)
    check("p-System : HELLO compiled by the 4A's compiler", "5      lines compiled" in text, text)
    listing = subprocess.run([sys.executable, UCSDDISK, dsk1, "ls"], capture_output=True, text=True).stdout
    check("p-System : HELLO.CODE written to #4 (DSK1)", "HELLO.CODE" in listing, listing)
    text = psystem(tmp, "X\\p\\p#4:HELLO\\n" + "\\p" * 8, 35000)
    lines = [line.strip() for line in text.split("\n")]
    check("p-System : HELLO run", all("PASCAL ON THE 99/8 {0}".format(i) in lines for i in (1, 2, 3)), text)
    text = psystem(tmp, "E\\p\\p\\p\\p\\n\\p\\p\\pI\\pPROGRAM T;BEGIN WRITELN(6*7) END.\\cC\\p\\pQ\\p\\pW\\p\\p#4:T\\n" +
                   "\\p" * 5 + "E" + "\\p" * 5 + "C\\p\\p\\p#4:T\\n\\p\\p#4:T\\n" + "\\p" * 16 + "X\\p\\p#4:T\\n" + "\\p" * 5, 90000)
    check("p-System : typed in the Editor (CTRL C), written, compiled, run", "42" in
          [line.strip() for line in text.split("\n")], text)

#
#       control.py (stage 11) : the emulator on the PC with -control, driven as the board is.
#       -load puts a file in physical RAM first.
#
def control(*words):
    """control.py -r <words> : its output (raises if it fails)."""
    return subprocess.run([sys.executable, os.path.join(ROOT, "scripts", "control.py"), "-r"] + list(words),
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=60, check=True).stdout.decode()

with tempfile.TemporaryDirectory() as tmp:
    with open(os.path.join(tmp, "load.bin"), "wb") as f:
        f.write(bytes([0x12, 0x34, 0x56, 0x78]))
    emulator = subprocess.Popen([EMULATOR, "-headless", "-time", "90000", "-control", "-storage", tmp,
                                 "-load", "load.bin@01F000"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        import time
        time.sleep(1)
        out = control("ppeek", "01F000", "4")
        check("-load : in physical RAM at $01F000", "01F000  12 34 56 78" in out, out)
        local = os.path.join(tmp, "local.bin")
        with open(local, "wb") as f:
            f.write(bytes(range(256)) * 40)                                         # Three WRITEs.
        control("put", local, "sent.bin")
        check("control : put", open(os.path.join(tmp, "sent.bin"), "rb").read() == bytes(range(256)) * 40)
        control("get", "sent.bin", os.path.join(tmp, "back.bin"))
        check("control : get", open(os.path.join(tmp, "back.bin"), "rb").read() == bytes(range(256)) * 40)
        check("control : ls", "sent.bin" in control("ls"))
        time.sleep(3)
        control("key", "space")
        time.sleep(3)
        check("control : key, screen", "FOR TI EXTENDED BASIC II" in control("screen"))
        control("type", "-w", "a")
        time.sleep(4)
        control("type", "-w", "10 PRINT 6*7\\nRUN\\n")
        time.sleep(1)
        check("control : type", "42" in [line.strip() for line in control("screen").split("\n")], control("screen"))
        control("poke", "8300", "AB", "CD")
        check("control : poke, peek", "8300  AB CD" in control("peek", "8300", "2"))
        check("control : regs", "PC=" in control("regs") and "R15=" in control("regs"))
        control("key", "f10")
        time.sleep(0.5)
        check("menu : F10 opens it", "the menu up" in control("status"))
        control("key", "esc")
        time.sleep(0.5)
        check("menu : Esc closes it", "the menu up" not in control("status"))
        control("shot", os.path.join(tmp, "shot.ppm"))
        check("control : shot", open(os.path.join(tmp, "shot.ppm"), "rb").read(15) == b"P6\n640 480\n255\n")
        if defender:
            import shutil
            shutil.copy(defender, os.path.join(tmp, "defender.ti8"))
            out = control("cart", "-f", "defender.ti8")
            check("control : cart -f (fastboot)", "Defender" in out and "Started : DEFENDER" in out, out)
            time.sleep(4)
            check("control : the cartridge started", "ONE PLAYER EASY" in control("screen"), control("screen"))
            out = control("cart", "-b", "a", "defender.ti8")
            check("control : cart -b a (Extended BASIC II)", "Started : TI EXTENDED BASIC II" in out, out)
            control("eject")
            check("control : eject", "(no cartridge)" in control("cart"))
            out = control("boot", "b")
            check("control : boot b (the p-System)", "Started : P-SYSTEM" in out, out)
    except subprocess.CalledProcessError as e:
        check("control : " + " ".join(e.cmd[3:]), False, e.stdout.decode())
    finally:
        emulator.kill()

print("{0} failed".format(failures) if failures else "All passed")
sys.exit(failures)
