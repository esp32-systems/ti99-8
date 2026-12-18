# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      tests.py
#       Purpose :   Checks of the TMS9995 emulation : each check is a short program (as9995,
#                   at $0100, ending with IDLE), run by the harness, and what it leaves is
#                   compared with what the TMS9995 Data Manual says.
#       Date :      18th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       Each check : a name, the program, the harness options, and what to expect :
#
#           R0-R15, WP, PC      a register's value
#           F                   the flags that are set, of L> A> EQ C OV OP X (the others
#                               must be clear)
#           MASK                the interrupt mask
#           Mhhhh               the word at $hhhh
#           CRUhhh              a CRU bit written
#           CY                  the cycles, to the end of the IDLE (CLKOUT cycles)
#           INT                 the interrupt levels taken, in order (0 the reset)
#
# *******************************************************************************************

import os, re, subprocess, sys, tempfile

BUILD = sys.argv[1] if len(sys.argv) > 1 else "build"
HARNESS = os.path.join(BUILD, "harness")
FLAGS = [("L>", 0x8000), ("A>", 0x4000), ("EQ", 0x2000), ("C", 0x1000),
         ("OV", 0x0800), ("OP", 0x0400), ("X", 0x0200)]

TESTS = [
    # ---------------------------------------------------------------- Loads and moves
    ("LI positive",     "li r1,1234h",                      [], {"R1": 0x1234, "F": "L> A>"}),
    ("LI zero",         "li r1,0",                          [], {"R1": 0, "F": "EQ"}),
    ("LI negative",     "li r1,8000h",                      [], {"R1": 0x8000, "F": "L>"}),
    ("MOV",             "li r1,0fffeh\n mov r1,r2",         [], {"R2": 0xFFFE, "F": "L>"}),
    ("MOVB *R+",        "li r1,2000h\n li r2,1234h\n movb *r1+,r2", ["-poke", "2000=AB00"],
                        {"R1": 0x2001, "R2": 0xAB34, "F": "L> OP"}),
    ("MOVB to memory",  "li r1,5500h\n movb r1,@2001h",     ["-poke", "2000=1122"], {"M2000": 0x1155, "F": "L> A>"}),
    ("MOV indexed",     "li r2,10h\n li r1,4444h\n mov r1,@2000h(r2)", [], {"M2010": 0x4444}),
    ("CLR SETO",        "li r1,5\n clr r1\n seto r2",       [], {"R1": 0, "R2": 0xFFFF}),
    ("SWPB",            "li r1,1234h\n swpb r1",            [], {"R1": 0x3412}),
    # ---------------------------------------------------------------- Arithmetic
    ("A overflow",      "li r1,7fffh\n li r2,1\n a r1,r2",  [], {"R2": 0x8000, "F": "L> OV"}),
    ("A carry",         "li r1,0ffffh\n li r2,1\n a r1,r2", [], {"R2": 0, "F": "EQ C"}),
    ("S borrow",        "li r1,1\n li r2,0\n s r1,r2",      [], {"R2": 0xFFFF, "F": "L>"}),
    ("S no borrow",     "li r1,3\n li r2,5\n s r1,r2",      [], {"R2": 2, "F": "L> A> C"}),
    ("S overflow",      "li r1,1\n li r2,8000h\n s r1,r2",  [], {"R2": 0x7FFF, "F": "L> A> C OV"}),
    ("AB",              "li r1,8000h\n li r2,8012h\n ab r1,r2", [], {"R2": 0x0012, "F": "EQ C OV"}),
    ("SB parity",       "li r1,0100h\n li r2,0800h\n sb r1,r2", [], {"R2": 0x0700, "F": "L> A> C OP"}),
    ("AI",              "li r1,10\n ai r1,-11",             [], {"R1": 0xFFFF, "F": "L>"}),
    ("INC overflow",    "li r1,7fffh\n inc r1",             [], {"R1": 0x8000, "F": "L> OV"}),
    ("INCT",            "li r1,0fffeh\n inct r1",           [], {"R1": 0, "F": "EQ C"}),
    ("DEC zero",        "li r1,0\n dec r1",                 [], {"R1": 0xFFFF, "F": "L>"}),
    ("DEC to zero",     "li r1,1\n dec r1",                 [], {"R1": 0, "F": "EQ C"}),
    ("DECT overflow",   "li r1,8001h\n dect r1",            [], {"R1": 0x7FFF, "F": "L> A> C OV"}),
    ("NEG",             "li r1,1\n neg r1",                 [], {"R1": 0xFFFF, "F": "L>"}),
    ("NEG zero",        "li r1,0\n neg r1",                 [], {"R1": 0, "F": "EQ C"}),
    ("NEG 8000",        "li r1,8000h\n neg r1",             [], {"R1": 0x8000, "F": "L> OV"}),
    ("ABS negative",    "li r1,0fffeh\n abs r1",            [], {"R1": 2, "F": "L>"}),
    ("ABS positive",    "li r1,5\n abs r1",                 [], {"R1": 5, "F": "L> A>"}),
    ("ABS 8000",        "li r1,8000h\n abs r1",             [], {"R1": 0x8000, "F": "L> OV"}),
    ("MPY",             "li r1,1000h\n li r2,30h\n mpy r1,r2", [], {"R2": 0x0003, "R3": 0x0000}),
    ("MPY large",       "li r1,0ffffh\n li r2,0ffffh\n mpy r1,r2", [], {"R2": 0xFFFE, "R3": 0x0001}),
    ("DIV",             "li r1,7\n li r2,0\n li r3,100\n div r1,r2", [], {"R2": 14, "R3": 2, "F": "L> A>"}),
    ("DIV overflow",    "li r1,1\n li r2,1\n li r3,5\n div r1,r2", [], {"R2": 1, "R3": 5, "F": "L> A> OV"}),
    ("MPYS",            "li r0,-3\n li r2,5\n mpys r2",     [], {"R0": 0xFFFF, "R1": 0xFFF1, "F": "L>"}),
    ("MPYS positive",   "li r0,-300\n li r2,-300\n mpys r2", [], {"R0": 0x0001, "R1": 0x5F90, "F": "L> A>"}),
    ("DIVS",            "li r0,0ffffh\n li r1,0fff1h\n li r2,4\n divs r2", [], {"R0": 0xFFFD, "R1": 0xFFFD, "F": "L>"}),
    ("DIVS overflow",   "li r0,7fffh\n li r1,0ffffh\n li r2,1\n divs r2", [], {"R0": 0x7FFF, "R1": 0xFFFF, "F": "L> A> OV"}),
    ("DIVS by zero",    "li r0,0\n li r1,5\n li r2,0\n divs r2", [], {"R0": 0, "R1": 5, "F": "EQ OV"}),
    # ---------------------------------------------------------------- Logic
    ("SZC",             "li r1,0f0fh\n li r2,00ffh\n szc r1,r2", [], {"R2": 0x00F0, "F": "L> A>"}),
    ("SOC",             "li r1,0f0fh\n li r2,00ffh\n soc r1,r2", [], {"R2": 0x0FFF, "F": "L> A>"}),
    ("SOCB",            "li r1,0100h\n li r2,0201h\n socb r1,r2", [], {"R2": 0x0301, "F": "L> A>"}),
    ("XOR",             "li r1,0ff0h\n li r2,0ff0h\n xor r1,r2", [], {"R2": 0, "F": "EQ"}),
    ("ANDI ORI",        "li r1,1234h\n andi r1,0ff0h\n ori r1,8000h", [], {"R1": 0x8230, "F": "L>"}),
    ("INV",             "li r1,0ff00h\n inv r1",            [], {"R1": 0x00FF, "F": "L> A>"}),
    ("COC",             "li r1,0101h\n li r2,0f0fh\n coc r1,r2", [], {"F": "L> A> EQ"}),
    ("CZC",             "li r1,0101h\n li r2,0f0fh\n czc r1,r2", [], {"F": "L> A>"}),
    # ---------------------------------------------------------------- Compares
    ("C signed/unsigned", "li r1,1\n li r2,0ffffh\n c r1,r2", [], {"F": "A>"}),
    ("C equal",         "li r1,1234h\n li r2,1234h\n c r1,r2", [], {"F": "EQ"}),
    ("C greater",       "li r1,0ffffh\n li r2,1\n c r1,r2", [], {"F": "L>"}),
    ("CB parity",       "li r1,0700h\n cb r1,r1",           [], {"F": "EQ OP"}),
    ("CI",              "li r1,5\n ci r1,4",                [], {"F": "L> A>"}),
    # ---------------------------------------------------------------- Shifts
    ("SRA",             "li r1,8001h\n sra r1,1",           [], {"R1": 0xC000, "F": "L> C"}),
    ("SRL",             "li r1,8001h\n srl r1,1",           [], {"R1": 0x4000, "F": "L> A> C"}),
    ("SLA overflow",    "li r1,4000h\n sla r1,1",           [], {"R1": 0x8000, "F": "L> OV"}),
    ("SLA carry",       "li r1,0c000h\n sla r1,1",          [], {"R1": 0x8000, "F": "L> C"}),
    ("SRC",             "li r1,1234h\n src r1,4",           [], {"R1": 0x4123, "F": "L> A>"}),
    ("Shift by R0",     "li r0,0fff2h\n li r1,10h\n srl r1,0", [], {"R1": 0x0004, "F": "L> A>"}),
    ("Shift by R0 = 0", "li r0,0\n li r1,0ffffh\n srl r1,0", [], {"R1": 0, "F": "EQ C"}),
    # ---------------------------------------------------------------- Jumps and branches
    ("Loop JNE",        "li r1,5\n clr r2\nlp: inc r2\n dec r1\n jne lp", [], {"R1": 0, "R2": 5}),
    ("JH JL",           "li r1,5\n ci r1,4\n jl bad\n jh good\nbad: seto r3\n jmp $+4\ngood: li r3,1", [], {"R3": 1}),
    ("JLT JGT",         "li r1,-1\n ci r1,0\n jgt bad\n jlt good\nbad: seto r3\n jmp $+4\ngood: li r3,1", [], {"R3": 1}),
    ("JLE JHE",         "li r1,4\n ci r1,4\n jle a1\n seto r3\na1: jhe a2\n seto r4\na2: jmp $+2", [], {"R3": 0, "R4": 0}),
    ("JOC JNC JNO JOP", "li r1,0ffffh\n inc r1\n jnc bad\n joc a1\nbad: seto r3\na1: jno a2\n seto r4\na2: li r1,0100h\n movb r1,r1\n jop a3\n seto r5\na3: jmp $+2",
                        [], {"R3": 0, "R4": 0, "R5": 0}),
    ("BL B",            "bl @sub\n li r6,2\n jmp done\nsub: li r5,1\n b *r11\ndone: jmp $+2", [], {"R5": 1, "R6": 2}),
    ("BLWP RTWP",       "blwp @vec\n li r6,2\n jmp done\nvec: word 8320h,sub\nsub: li r0,0aaaah\n rtwp\ndone: jmp $+2",
                        [], {"WP": 0x8300, "R6": 2, "M8320": 0xAAAA, "M833A": 0x8300}),
    ("XOP",             "xop @1234h,2\n jmp done\nsub: mov r11,r1\n stst r2\n rtwp\ndone: jmp $+2",
                        ["-poke", "0048=8340", "-poke", "004A=0106"], {"M8342": 0x1234, "M8344": 0xC200}),
    ("X",               "li r1,0582h\n li r2,7\n x r1",      [], {"R2": 8}),
    ("X immediate",     "li r1,0202h\n x r1\n word 5555h\n li r3,1", [], {"R2": 0x5555, "R3": 1}),
    # ---------------------------------------------------------------- Status and workspace
    ("STWP LWPI",       "lwpi 8340h\n stwp r0",             [], {"WP": 0x8340, "M8340": 0x8340}),
    ("STST LST",        "li r1,0f00fh\n lst r1\n stst r2",  [], {"R2": 0xF00F, "F": "L> A> EQ C"}),
    ("LWP",             "li r1,8360h\n lwp r1\n li r0,1",   [], {"WP": 0x8360, "M8360": 1}),
    ("LIMI",            "limi 3",                           [], {"MASK": 3}),
    # ---------------------------------------------------------------- CRU
    ("SBO SBZ",         "li r12,40h\n sbo 1\n sbz 2",       [], {"CRU021": 1, "CRU022": 0}),
    ("TB",              "li r12,40h\n tb 3",                ["-cru", "23=1"], {"F": "L> A> EQ"}),
    ("TB negative",     "li r12,40h\n tb -2",               ["-cru", "1E=0"], {"F": "L> A>"}),
    ("LDCR byte",       "li r12,40h\n li r1,0500h\n ldcr r1,4", [],
                        {"CRU020": 1, "CRU021": 0, "CRU022": 1, "CRU023": 0, "F": "L> A>"}),
    ("LDCR word",       "li r12,40h\n li r1,8001h\n ldcr r1,16", [], {"CRU020": 1, "CRU02E": 0, "CRU02F": 1, "F": "L>"}),
    ("STCR byte",       "li r12,40h\n clr r2\n stcr r2,4",  ["-cru", "20=1", "-cru", "22=1"], {"R2": 0x0500, "F": "L> A>"}),
    ("STCR word",       "li r12,40h\n stcr r2,16",           ["-cru", "20=1", "-cru", "2F=1"], {"R2": 0x8001, "F": "L>"}),
    ("Flag register",   "li r12,1ee0h\n sbo 5\n tb 5\n jne bad\n tb 6\n jeq bad\n li r3,1\nbad: jmp $+2", [], {"R3": 1}),
    # ---------------------------------------------------------------- Interrupts
    ("MID",             "word 0000h\n li r3,1",             ["-poke", "0008=8380", "-poke", "000A=0200", "-poke", "0200=0340"],
                        {"WP": 0x8380, "PC": 0x0202, "MASK": 1, "INT": "0 6"}),
    ("MID flag",        "word 0c00h\n jmp $",               ["-poke", "0008=8380", "-poke", "000A=0200",
                                                             "-poke", "0200=020C", "-poke", "0202=1FDA", "-poke", "0204=1F00",
                                                             "-poke", "0206=1301", "-poke", "0208=0700", "-poke", "020A=0340"],
                        {"R0": 0, "INT": "0 6"}),
    ("INT1 masked",     "limi 0\n li r1,100\nlp: dec r1\n jne lp", ["-int1", "50"], {"INT": "0", "R1": 0}),
    ("INT1",            "limi 1\n li r1,100\nlp: dec r1\n jne lp", ["-int1", "50", "-poke", "0004=83A0", "-poke", "0006=0200", "-poke", "0200=0340"],
                        {"WP": 0x83A0, "MASK": 0, "INT": "0 1", "M83BA": 0x8300}),
    ("NMI",             "limi 0\n li r1,100\nlp: dec r1\n jne lp", ["-nmi", "50", "-poke", "FFFC=83C0", "-poke", "FFFE=0200", "-poke", "0200=0340"],
                        {"WP": 0x83C0, "MASK": 0, "INT": "0 5"}),
    ("IDLE wakes",      "limi 1\n idle\n li r3,1",          ["-int1", "200", "-poke", "0004=83A0", "-poke", "0006=0200", "-poke", "0200=0380"],
                        {"R3": 1, "INT": "0 1"}),
    # ---------------------------------------------------------------- Cycles (Table 9 + 10, a wait state a byte)
    ("Cycles IDLE",     "",                                 [], {"CY": 8 + 2}),
    ("Cycles A",        "a r1,r2",                          [], {"CY": (8 + 8) + 10}),
    ("Cycles MOV modes", "li r1,2000h\n mov *r1+,@2000h(r2)", [], {"CY": (6 + 6) + (6 + 5 + 5 + 14) + 10}),
    ("Cycles no wait",  "a r1,r2",                          ["-nowait"], {"CY": 8 + 8}),
]

AS9995 = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "..", "build", "as9995")

def ti_syntax(line):
    """A check's line (written for asl) in TI's syntax for as9995 : 0ffffh is >ffff, a
    label's colon goes, word is data."""
    line = re.sub(r"\b([0-9][0-9a-fA-F]*)[hH]\b", lambda m: ">" + m.group(1), line)
    label = ""
    if ":" in line.split()[0]:
        label, line = line.split(":", 1)
    words = line.strip().split(None, 1)
    if words and words[0].lower() == "word":
        words[0] = "data"
    return "{0:7}{1}".format(label, " ".join(words))

def assemble(source, folder):
    """Assemble a check's program at $0100, IDLE added at the end ; the binary's name
    ($0100-$7FFF, >FF after the program)."""
    asm = os.path.join(folder, "t.asm")
    with open(asm, "w") as f:
        f.write("       aorg >0100\n")
        for line in source.split("\n"):
            if line.strip():
                f.write(ti_syntax(line.strip()) + "\n")
        f.write("       idle\n       end\n")
    image = os.path.join(folder, "t.img")
    subprocess.run([AS9995, "-o", image, asm], check=True, stdout=subprocess.DEVNULL)
    code = open(image, "rb").read()[0x100:0x8000]
    binary = os.path.join(folder, "t.bin")
    with open(binary, "wb") as f:
        f.write(code + b"\xff" * (0x7F00 - len(code)))
    return binary

def run(binary, options):
    """Run the harness : its report as a dictionary."""
    out = subprocess.run([HARNESS, binary] + options, stdout=subprocess.PIPE, check=True).stdout.decode()
    lines = out.strip().split("\n")
    first = lines[0].split()
    result = {"WP": int(first[1], 16), "PC": int(first[3], 16), "ST": int(first[5], 16), "CY": int(first[7])}
    for line in lines[1:]:
        key, _, value = line.partition(" ")
        result[key] = value.strip() if key == "INT" else int(value, 16) if not key.startswith("CRU") else int(value)
    return result

checks = failures = 0
with tempfile.TemporaryDirectory() as folder:
    for name, source, options, expect in TESTS:
        addresses = [k[1:] for k in expect if k.startswith("M") and k != "MASK"]
        try:
            binary = assemble(source, folder)
        except subprocess.CalledProcessError:
            print("FAIL %-20s does not assemble" % name)
            failures += 1
            continue
        result = run(binary, options + addresses)
        for key, want in expect.items():
            checks += 1
            if key == "F":
                got = " ".join(n for n, bit in FLAGS if result["ST"] & bit)
                ok = got == " ".join(n for n, bit in FLAGS if n in want.split())
            elif key == "MASK":
                got = result["ST"] & 15
                ok = got == want
            elif key == "INT":
                got = result.get("INT", "")
                ok = got == want
            else:
                got = result.get(key)
                ok = got == want
            if not ok:
                failures += 1
                show = lambda v: "$%04X" % v if isinstance(v, int) and key not in ("CY", "MASK") else str(v)
                print("FAIL %-20s %-6s got %s, wanted %s" % (name, key, show(got), show(want)))

print("%d checks, %d failed" % (checks, failures))
sys.exit(1 if failures else 0)
