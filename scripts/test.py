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
#       Stage 1 (the framework) : the check application's colour bars and beep.
#       Stage 2 (the CPU) : the TMS9995 instruction checks (machine/library/tms9995/test).
#       Stage 4 (the memory) : the decoder and mapper checks (machine/apps/ti99_8/test), and
#       ROM0's start up : the map it loads, the top of memory it finds.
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
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=60)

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

with tempfile.TemporaryDirectory() as tmp:
    bmp, wav = os.path.join(tmp, "bars.bmp"), os.path.join(tmp, "beep.wav")
    result = run(["-screenshot", bmp, "-wav", wav])
    check("framework : runs and stops", result.returncode == 0, result.stdout.decode(errors="replace")[-200:])
    if os.path.exists(bmp):
        width, height, pixel = read_bmp(bmp)
        top = [pixel(width * (2 * i + 1) // 32, height // 4) for i in range(16)]
        bottom = [pixel(width * (2 * i + 1) // 32, height * 7 // 8) for i in range(16)]
        check("framework : 16 bars, 2-15 different", len(set(top[2:])) == 14, str(top))
        check("framework : white bar 15, black bar 1", top[15] == (255, 255, 255) and top[1] == (0, 0, 0), str(top))
        check("framework : bottom quarter reversed", bottom == top[::-1], str(bottom))
    else:
        check("framework : screenshot made", False)
    if os.path.exists(wav):
        hz, seconds = frequency(wav)
        check("framework : 1kHz beep", 950 < hz < 1050, "{0:.0f}Hz".format(hz))
        check("framework : beep half a second", 0.45 < seconds < 0.55, "{0:.2f}s".format(seconds))
    else:
        check("framework : WAV made", False)

cpu = subprocess.run(["make", "-s", "-C", os.path.join(ROOT, "machine", "library", "tms9995", "test")],
                     stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
report = cpu.stdout.decode(errors="replace").strip().split("\n")
check("TMS9995 : instruction checks (" + report[-1] + ")", cpu.returncode == 0, "\n".join(report[-10:]))

memory = subprocess.run(["make", "-s", "-C", os.path.join(ROOT, "machine", "apps", "ti99_8", "test")],
                        stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
report = memory.stdout.decode(errors="replace").strip().split("\n")
check("memory : decoder and mapper checks (" + report[-1] + ")", memory.returncode == 0, "\n".join(report[-10:]))

def state(args):
    """Run ROM0 for a second ; the -state file as a dictionary."""
    with tempfile.TemporaryDirectory() as tmp:
        name = os.path.join(tmp, "state.txt")
        run(["-state", name] + args, 1000)
        if not os.path.exists(name):
            return {}
        return dict(line.split() for line in open(name) if line.strip())

POWER_UP_MAP = ["00FF0000", "00FF0000", "00000800", "00001800", "00FF4000", "00FF5000", "00FF6000", "00FF7000",
                "00FF0000", "00FF0000", "00002800", "00003800", "00004800", "00005800", "00006800", "00007800"]
s = state([])
check("start up : map file 0 loaded (ROM0 >0C0E)", [s.get("MAP%X" % i) for i in range(16)] == POWER_UP_MAP,
      str([s.get("MAP%X" % i) for i in range(16)]))
check("start up : 4A mode", s.get("CRUS") == "1")
top = s.get("SRAM420", "") + s.get("SRAM422", "")                                  # XOP 5's R8, R9 (WP >8410)
check("start up : XOP 4,5 finds the top of memory, $030000", top == "00030000", top)
s = state(["-noexpansion"])
top = s.get("SRAM420", "") + s.get("SRAM422", "")
check("start up : -noexpansion, $010000", top == "00010000", top)

print("{0} failed".format(failures) if failures else "All passed")
sys.exit(failures)
