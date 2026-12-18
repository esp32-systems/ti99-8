# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      xas99fix.py
#       Purpose :   Assembles a restored TI-99/8 source module with xas99, first fixing what
#                   TI's assembler took and xas99 does not : a bare symbol used as a memory
#                   address (MOV R1,SAVTYP for MOV R1,@SAVTYP ; TI's assembler took a symbol
#                   whose value is not a register as an address : ROM1 >2FEA has C801 859A),
#                   whether the symbol is in the module or REF'd from another ; and an @ in
#                   an immediate operand (CI R8,@NUM$*256), which TI's ignored.
#       Date :      18th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       xas99fix.py <xas99.py> <module> <xas99 options...>
#
#       Run in the folder of the restored source. The module's file is changed in place (it
#       is the build copy) : each operand xas99 calls an "Invalid register" gets an @, and it
#       is assembled again, until nothing is left to fix.
#

import re, subprocess, sys

GENERAL2 = set("A AB C CB S SB SOC SOCB SZC SZCB MOV MOVB".split())                  # Both operands general,
GENERAL1 = set("""COC CZC XOR MPY DIV LDCR STCR XOP B BL BLWP CLR NEG INV INC INCT DEC DECT SWPB
                  SETO ABS X DIVS MPYS LST LWP""".split())                          # the first only.

BUILTINS = set("SCAN PAD GPLWS SOUND VDPRD VDPSTA VDPWD VDPWA SPCHRD SPCHWT GRMRD GRMRA GRMWD GRMWA".split())

def builtins(lines):
    """xas99 knows these names (VDPRD is >8800) and gives a REF of one its own value, not the
    DEF of another module (INTSIM's are relative to R15 : VDPRD EQU >8800->8C02). A module that
    REFs or DEFs one has it renamed X+name, all through."""
    names = set()
    for l in lines:
        m = re.match(r"\S*\s+(REF|DEF)\s+(\S+)", l)
        if m:
            names.update(n for n in m.group(2).split(",") if n in BUILTINS)
    if not names:
        return lines
    pattern = re.compile(r"(?<![A-Z0-9$_])(" + "|".join(sorted(names)) + r")(?![A-Z0-9$_])")
    out = []
    for l in lines:
        if l.startswith("*"):
            out.append(l)
            continue
        code, comment = split(l)
        out.append(pattern.sub(lambda m: ("X" + m.group(1))[:6], code) + comment)
    return out

def split(line):
    """(code, comment) : the comment starts two spaces after the operand (outside '...')."""
    m = re.match(r"(\S*\s+\S+\s+(?:'[^']*'|[^\s'])*)(.*)$", line)
    return (m.group(1), m.group(2)) if m else (line, "")

def references(lines):
    """External symbols, which xas99 cannot take bare (it fails without saying where) : an @
    before each general operand starting with one."""
    refs = set()
    for l in lines:
        m = re.match(r"\S*\s+REF\s+(\S+)", l)
        if m:
            refs.update(m.group(1).split(","))
    out = []
    for l in lines:
        m = re.match(r"(\S*\s+)(\S+)(\s+)(\S+)(.*)$", l)
        if m and not l.startswith("*") and (m.group(2) in GENERAL2 or m.group(2) in GENERAL1):
            ops = m.group(4).split(",")
            count = 2 if m.group(2) in GENERAL2 else 1
            for k in range(min(count, len(ops))):
                name = re.match(r"[A-Z$_][A-Z0-9$_]*", ops[k])
                if name and name.group(0) in refs:
                    ops[k] = "@" + ops[k]
            l = m.group(1) + m.group(2) + m.group(3) + ",".join(ops) + m.group(5)
        m = re.match(r"(\S*\s+)(LI|AI|ANDI|ORI|CI|LIMI|LWPI)(\s+)(\S+)(.*)$", l)      # An @ in an immediate :
        if m and not l.startswith("*"):                                             # TI's ignored it (ROM1
            ops = m.group(4).split(",")                                             # has CI R8,>AE00).
            ops[-1] = ops[-1].lstrip("@")
            l = m.group(1) + m.group(2) + m.group(3) + ",".join(ops) + m.group(5)
        out.append(l)
    return out

def main():
    xas99, module, options = sys.argv[1], sys.argv[2], sys.argv[3:]
    lines = open(module, encoding="latin-1").read().split("\n")
    open(module, "w", encoding="latin-1").write("\n".join(references(builtins(lines))))
    for attempt in range(50):
        run = subprocess.run([sys.executable, xas99, module] + options, capture_output=True, text=True)
        report = run.stdout + run.stderr
        fixes = re.findall(r"> \S+ <\d+> (\d+) - (.*)\n\*+ Error: Invalid register: (\S+)", report)
        lines = open(module, encoding="latin-1").read().split("\n")
        changed = False
        for number, text, operand in fixes:
            i = int(number) - 1
            if 0 <= i < len(lines) and lines[i].rstrip() == text.rstrip():
                fixed = re.sub(r"(?<=[\s,])" + re.escape(operand) + r"(?=[\s,]|$)", "@" + operand, lines[i], count=1)
                if fixed != lines[i]:
                    lines[i] = fixed; changed = True
        if not changed:
            sys.stdout.write(report)
            sys.exit(run.returncode)
        open(module, "w", encoding="latin-1").write("\n".join(lines))
    sys.exit("xas99fix : too many passes")

if __name__ == "__main__":
    main()
