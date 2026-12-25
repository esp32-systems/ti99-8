# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      dis9995.py
#       Purpose :   TMS9995 disassembler : a binary at an address, from a start to an end.
#       Date :      18th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       dis9995.py <binary> <load address> <from> <to>          (addresses in hex)
#
# *******************************************************************************************

import sys

OPS = [
    (0xA000, 0xF000, "a", "D"), (0xB000, 0xF000, "ab", "D"), (0x8000, 0xF000, "c", "D"),
    (0x9000, 0xF000, "cb", "D"), (0x6000, 0xF000, "s", "D"), (0x7000, 0xF000, "sb", "D"),
    (0xE000, 0xF000, "soc", "D"), (0xF000, 0xF000, "socb", "D"), (0x4000, 0xF000, "szc", "D"),
    (0x5000, 0xF000, "szcb", "D"), (0xC000, 0xF000, "mov", "D"), (0xD000, 0xF000, "movb", "D"),
    (0x2000, 0xFC00, "coc", "R"), (0x2400, 0xFC00, "czc", "R"), (0x2800, 0xFC00, "xor", "R"),
    (0x3800, 0xFC00, "mpy", "R"), (0x3C00, 0xFC00, "div", "R"), (0x2C00, 0xFC00, "xop", "X"),
    (0x3000, 0xFC00, "ldcr", "X"), (0x3400, 0xFC00, "stcr", "X"),
    (0x0400, 0xFFC0, "blwp", "S"), (0x0440, 0xFFC0, "b", "S"), (0x0480, 0xFFC0, "x", "S"),
    (0x04C0, 0xFFC0, "clr", "S"), (0x0500, 0xFFC0, "neg", "S"), (0x0540, 0xFFC0, "inv", "S"),
    (0x0580, 0xFFC0, "inc", "S"), (0x05C0, 0xFFC0, "inct", "S"), (0x0600, 0xFFC0, "dec", "S"),
    (0x0640, 0xFFC0, "dect", "S"), (0x0680, 0xFFC0, "bl", "S"), (0x06C0, 0xFFC0, "swpb", "S"),
    (0x0700, 0xFFC0, "seto", "S"), (0x0740, 0xFFC0, "abs", "S"), (0x0180, 0xFFC0, "divs", "S"),
    (0x01C0, 0xFFC0, "mpys", "S"),
    (0x1000, 0xFF00, "jmp", "J"), (0x1100, 0xFF00, "jlt", "J"), (0x1200, 0xFF00, "jle", "J"),
    (0x1300, 0xFF00, "jeq", "J"), (0x1400, 0xFF00, "jhe", "J"), (0x1500, 0xFF00, "jgt", "J"),
    (0x1600, 0xFF00, "jne", "J"), (0x1700, 0xFF00, "jnc", "J"), (0x1800, 0xFF00, "joc", "J"),
    (0x1900, 0xFF00, "jno", "J"), (0x1A00, 0xFF00, "jl", "J"), (0x1B00, 0xFF00, "jh", "J"),
    (0x1C00, 0xFF00, "jop", "J"), (0x1D00, 0xFF00, "sbo", "C"), (0x1E00, 0xFF00, "sbz", "C"),
    (0x1F00, 0xFF00, "tb", "C"),
    (0x0800, 0xFF00, "sra", "H"), (0x0900, 0xFF00, "srl", "H"), (0x0A00, 0xFF00, "sla", "H"),
    (0x0B00, 0xFF00, "src", "H"),
    (0x0200, 0xFFF0, "li", "I"), (0x0220, 0xFFF0, "ai", "I"), (0x0240, 0xFFF0, "andi", "I"),
    (0x0260, 0xFFF0, "ori", "I"), (0x0280, 0xFFF0, "ci", "I"),
    (0x02A0, 0xFFF0, "stwp", "W"), (0x02C0, 0xFFF0, "stst", "W"), (0x0080, 0xFFF0, "lst", "W"),
    (0x0090, 0xFFF0, "lwp", "W"),
    (0x02E0, 0xFFFF, "lwpi", "M"), (0x0300, 0xFFFF, "limi", "M"),
    (0x0340, 0xFFFF, "idle", "N"), (0x0360, 0xFFFF, "rset", "N"), (0x0380, 0xFFFF, "rtwp", "N"),
    (0x03A0, 0xFFFF, "ckon", "N"), (0x03C0, 0xFFFF, "ckof", "N"), (0x03E0, 0xFFFF, "lrex", "N"),
]

def disassemble(word, address):
    """One instruction at address : (text, length in bytes)."""
    op = word(address)
    a = address + 2
    for code, mask, name, form in OPS:
        if op & mask == code:
            break
    else:
        return "data >%04x" % op, 2
    def general(t, r):
        nonlocal a
        if t == 0:
            return "r%d" % r
        if t == 1:
            return "*r%d" % r
        if t == 3:
            return "*r%d+" % r
        w = word(a)
        a += 2
        return "@>%04x" % w if r == 0 else "@>%04x(r%d)" % (w, r)
    ts, s, td, d = (op >> 4) & 3, op & 15, (op >> 10) & 3, (op >> 6) & 15
    if form == "D":
        src = general(ts, s)
        text = "%-5s%s,%s" % (name, src, general(td, d))
    elif form == "R":
        text = "%-5s%s,r%d" % (name, general(ts, s), d)
    elif form == "X":
        text = "%-5s%s,%d" % (name, general(ts, s), d)
    elif form == "S":
        text = "%-5s%s" % (name, general(ts, s))
    elif form == "J":
        disp = op & 0xFF
        disp = disp - 256 if disp & 0x80 else disp
        text = "%-5s>%04x" % (name, (address + 2 + 2 * disp) & 0xFFFF)
    elif form == "C":
        disp = op & 0xFF
        text = "%-5s%d" % (name, disp - 256 if disp & 0x80 else disp)
    elif form == "H":
        text = "%-5sr%d,%d" % (name, op & 15, (op >> 4) & 15)
    elif form == "I":
        text = "%-5sr%d,>%04x" % (name, op & 15, word(a))
        a += 2
    elif form == "W":
        text = "%-5sr%d" % (name, op & 15)
    elif form == "M":
        text = "%-5s>%04x" % (name, word(a))
        a += 2
    else:
        text = name
    return text, a - address

def main():
    data = open(sys.argv[1], "rb").read()
    load, start, end = (int(x, 16) for x in sys.argv[2:5])
    word = lambda a: (data[a - load] << 8) | data[a - load + 1] if 0 <= a - load < len(data) - 1 else 0
    a = start
    while a < end:
        text, size = disassemble(word, a)
        words = " ".join("%04x" % word(a + i) for i in range(0, size, 2))
        print("%04x  %-15s %s" % (a, words, text))
        a += size

if __name__ == "__main__":
    main()
