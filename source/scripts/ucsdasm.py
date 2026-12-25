#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      ucsdasm.py
#       Purpose :   The UCSD p-System (IV.0) TMS9900 assembler, in Python : a source file in
#                   its language, out a p-System code file to link (ucsdlink.py)
#       Date :      19th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       ucsdasm.py <source> <output.CODE> [-l <listing>] [-I <folder>]...
#
#       The source is plain text, or a p-System .TEXT file. Its language is the one TI's
#       "UCSD p-System Assembler" (1041569-1, Part A) describes : a label in the first column
#       (a colon after it optional), the op-code, the operands, a ; comment.
#
#           .PROC / .FUNC / .RELPROC / .RELFUNC name[,words]     a routine, to .END
#           .EQU .WORD .BYTE .BLOCK .ASCII .ALIGN .ORG .RADIX
#           .DEF .REF .PUBLIC .PRIVATE name[:words] .CONST .INTERP
#           .IF expr [= or <> expr] / .ELSE / .ENDC ; .MACRO name / .ENDM (%1-%9)
#           .ASECT / .PSECT ; .INCLUDE file ; the listing ones (.TITLE, .LIST ...) taken, ignored
#
#       Numbers : 12 or 12. decimal, 0FC00H hex, 17Q octal, 101T binary ; "AB" a character
#       constant ; $ the location counter, $1-$99999 local labels (to the next label).
#       Expressions are worked out left to right, no precedence ; < > group. Operators : + - *
#       / // (unsigned) % (unsigned MOD) ! or .OR, & or .AND, ^ or .XOR, ~ or .NOT (unary).
#       Names : the first eight characters count, case and _ do not.
#
#       The code file (UCSD "Internal Architecture", 2232400, Code File Organization) :
#           block 0     the segment dictionary : one Seprt_Seg, M_9900, version IV, with
#                       linker information
#           block 1 on  the segment : its header (11 words), then each routine : EXITIC (a word
#                       pointer to the top of its relocation list), DATASIZE (-1 : native code),
#                       the code, its relocation list (SegRel, BaseRel, InterpRel, ProcRel
#                       sublists, from the top down, then a RelocEnd). Then the routine
#                       dictionary : the routines' DATASIZE word pointers, n down to 1, and
#                       their count, which the header's first word points to.
#           then        the linker information : 8 word records, the last EOFMark.
#       Words are high byte first (the TMS9900's order), as TI's assembler writes them.
#
# *******************************************************************************************

import os, re, struct, sys

BLOCK = 512

# *******************************************************************************************
#
#                                   The TMS9900's instructions
#
# *******************************************************************************************

TWO = { "a": 0xA000, "ab": 0xB000, "c": 0x8000, "cb": 0x9000, "s": 0x6000, "sb": 0x7000,
        "soc": 0xE000, "socb": 0xF000, "szc": 0x4000, "szcb": 0x5000, "mov": 0xC000, "movb": 0xD000 }
JUMP = { "jmp": 0x1000, "jlt": 0x1100, "jle": 0x1200, "jeq": 0x1300, "jhe": 0x1400, "jgt": 0x1500,
         "jne": 0x1600, "jnc": 0x1700, "joc": 0x1800, "jno": 0x1900, "jl": 0x1A00, "jh": 0x1B00,
         "jop": 0x1C00 }
CRUBIT = { "sbo": 0x1D00, "sbz": 0x1E00, "tb": 0x1F00 }
TOREG = { "coc": 0x2000, "czc": 0x2400, "xor": 0x2800, "mpy": 0x3800, "div": 0x3C00 }
COUNT = { "ldcr": 0x3000, "stcr": 0x3400, "xop": 0x2C00 }
SHIFT = { "sra": 0x0800, "srl": 0x0900, "sla": 0x0A00, "src": 0x0B00 }
ONE = { "blwp": 0x0400, "b": 0x0440, "x": 0x0480, "clr": 0x04C0, "neg": 0x0500, "inv": 0x0540,
        "inc": 0x0580, "inct": 0x05C0, "dec": 0x0600, "dect": 0x0640, "bl": 0x0680, "swpb": 0x06C0,
        "seto": 0x0700, "abs": 0x0740, "divs": 0x0180, "mpys": 0x01C0 }
IMMEDIATE = { "li": 0x0200, "ai": 0x0220, "andi": 0x0240, "ori": 0x0260, "ci": 0x0280 }
REGONLY = { "stwp": 0x02A0, "stst": 0x02C0, "lst": 0x0080, "lwp": 0x0090 }
IMMONLY = { "lwpi": 0x02E0, "limi": 0x0300 }
NONE = { "idle": 0x0340, "rset": 0x0360, "rtwp": 0x0380, "ckon": 0x03A0, "ckof": 0x03C0,
         "lrex": 0x03E0, "nop": 0x1000, "rt": 0x045B }

# Linker information types, relocation types.
EOFMARK, GLOBREF, PUBLREF, PRIVREF, CONSTREF, GLOBDEF, PUBLDEF, CONSTDEF, EXTPROC, EXTFUNC, \
    SEPPROC, SEPFUNC = range(12)
RELOCEND, SEGREL, BASEREL, INTERPREL, PROCREL = range(5)

class AsmError(Exception):
    pass

def Name(text):
    """A name as the assembler keeps it : upper case, no _, the first eight characters."""
    return text.replace("_", "").upper()[:8]

# *******************************************************************************************
#
#                                       Values
#
#       kind : "abs" a number ; "rel" an offset in the routine (relocated) ; "ext" a symbol
#       of another unit (sym : (linker information type, name)), plus the offset.
#
# *******************************************************************************************

class Value:
    def __init__(self, value, kind="abs", sym=None, forward=False):
        self.value, self.kind, self.sym, self.forward = value & 0xFFFF, kind, sym, forward

# *******************************************************************************************
#
#                                       The assembler
#
# *******************************************************************************************

class Assembler:
    def __init__(self, folders):
        self.folders = folders

    # ---------------------------------------------------------------------------------------
    #                                     Source text
    # ---------------------------------------------------------------------------------------

    def ReadSource(self, path):
        data = open(path, "rb").read()
        if len(data) >= 1024 and len(data) % 1024 == 0 and data[:1024].count(0) > 900:
            data = TextToPlain(data)                                            # A .TEXT file.
        return data.decode("latin-1").replace("\r\n", "\n").replace("\r", "\n").split("\n")

    def FindInclude(self, name, here):
        name = name.split(":")[-1].strip()                                      # VOLUME: off.
        candidates = [name, name + ".TEXT"]
        for folder in [here] + self.folders:
            try:
                files = os.listdir(folder or ".")
            except OSError:
                continue
            for c in candidates:
                for f in files:
                    if f.upper() == c.upper():
                        return os.path.join(folder, f)
        raise AsmError("include file " + name + " not found")

    # ---------------------------------------------------------------------------------------
    #                                     The passes
    # ---------------------------------------------------------------------------------------

    def Assemble(self, path):
        self.labels = {}                                                        # Pass 1's labels.
        for self.pass_ in (1, 2):
            self.Pass(path)
        return self.CodeFile()

    def Pass(self, path):
        self.globals = { "R%d" % i: Value(i) for i in range(16) }
        self.globalOrder = []
        self.radix = 10
        self.routines = []
        self.routine = None                                                     # The current one.
        self.asect = False
        self.macros = {}
        self.scope = 0                                                          # Local label scope.
        self.listing = []
        self.ended = False
        self.expansion = 0
        self.Lines(self.ReadSource(path), path, os.path.dirname(path), True)
        if self.routine is not None:
            self.EndRoutine()

    def Lines(self, lines, path, here, includable, macroScope=None):
        conditions = []                                                         # .IF : assembling ?
        n = 0
        while n < len(lines):
            line = lines[n]
            n += 1
            self.where = "{0}:{1}".format(os.path.basename(path), n)
            if self.ended:
                break
            label, op, operands = self.Split(line)
            op = op.upper()
            if op in (".IF", ".ELSE", ".ENDC"):
                if op == ".IF":
                    conditions.append(all(conditions) and self.Condition(operands))
                    if not all(conditions[:-1]):
                        conditions[-1] = False
                elif not conditions:
                    raise AsmError(op + " without .IF")
                elif op == ".ELSE":
                    conditions[-1] = all(conditions[:-1]) and not conditions[-1] and not getattr(self, "_taken", False)
                else:
                    conditions.pop()
                continue
            if not all(conditions):
                continue
            if op == ".MACRO":
                body = []
                while n < len(lines) and self.Split(lines[n])[1].upper() != ".ENDM":
                    body.append(lines[n])
                    n += 1
                n += 1
                self.macros[Name(operands.split()[0] if operands.split() else label)] = body
                continue
            if op == ".INCLUDE":
                if not includable:
                    raise AsmError(".INCLUDE inside an included file or macro")
                name = operands.split()[0]
                include = self.FindInclude(name, here)
                self.Lines(self.ReadSource(include), include, os.path.dirname(include), False)
                continue
            if op and not op.startswith(".") and Name(op) in self.macros and op.lower() not in self.AllOps():
                self.Macro(label, Name(op), operands, path, here)
                continue
            self.Statement(line, label, op, operands, macroScope)
        if conditions:
            raise AsmError(".IF without .ENDC")

    def AllOps(self):
        return set(TWO) | set(JUMP) | set(CRUBIT) | set(TOREG) | set(COUNT) | set(SHIFT) | set(ONE) | \
               set(IMMEDIATE) | set(REGONLY) | set(IMMONLY) | set(NONE)

    def Macro(self, label, name, operands, path, here):
        params = self.SplitOperands(operands)
        self.expansion += 1
        scope = ("macro", self.expansion)
        outer = self.scope
        args = []
        for p in params:                                                        # A local label keeps
            p = p.strip()                                                       # its own scope.
            if re.fullmatch(r"\$\d+", p):
                p = "$@{0}@{1}".format(outer if not isinstance(outer, tuple) else "m%d" % outer[1], p[1:])
            args.append(p)
        body = []
        for line in self.StripComments(self.macros[name]):
            body.append(re.sub(r"%([1-9])", lambda m: args[int(m.group(1)) - 1] if int(m.group(1)) <= len(args) else "", line))
        if label:
            self.Statement(label, label, "", "", None)
        saved = self.scope
        self.scope = scope
        self.Lines(body, path, here, False, scope)
        self.scope = saved

    def StripComments(self, lines):
        out = []
        for line in lines:
            q = False
            for i, ch in enumerate(line):
                if ch == '"':
                    q = not q
                elif ch == ";" and not q:
                    line = line[:i]
                    break
            out.append(line.rstrip())
        return out

    # ---------------------------------------------------------------------------------------
    #                                  Splitting a line
    # ---------------------------------------------------------------------------------------

    def Split(self, line):
        """(label, op-code, operands) : the comment taken off."""
        line = self.StripComments([line.replace("\t", " ")])[0]
        if not line.strip():
            return "", "", ""
        label = ""
        if line[0] != " ":
            m = re.match(r"([^\s:]+):?", line)
            label = m.group(1)
            line = line[m.end():]
            if label.startswith("."):                                         # A directive in
                return "", label, line.strip()                                 # column 1.
        parts = line.strip().split(None, 1)
        if not parts:
            return label, "", ""
        return label, parts[0], parts[1].strip() if len(parts) > 1 else ""

    def SplitOperands(self, text):
        """The operands, split at the commas outside strings and brackets."""
        out, cur, q, depth = [], "", False, 0
        for ch in text:
            if ch == '"':
                q = not q
            if not q:
                if ch in "<(":
                    depth += 1
                elif ch in ">)" and depth > 0:
                    depth -= 1
                elif ch == "," and depth == 0:
                    out.append(cur)
                    cur = ""
                    continue
            cur += ch
        if cur.strip() or out:
            out.append(cur)
        return [o.strip() for o in out]

    # ---------------------------------------------------------------------------------------
    #                                     Statements
    # ---------------------------------------------------------------------------------------

    def Statement(self, line, label, op, operands, macroScope):
        lc = self.Here()
        if label and op.upper() != ".EQU":
            self.DefineLabel(label, macroScope)
        start = len(self.routine["code"]) if self.routine else 0
        if op:
            self.Operation(label, op, operands)
        if self.pass_ == 2:
            code = self.routine["code"][start:] if self.routine and not self.asect else b""
            if op.upper() == ".EQU":
                code = struct.pack(">H", self.Symbols()[Name(label)].value)
            self.listing.append((lc, bytes(code), line))

    def Here(self):
        if self.asect:
            return self.alc
        return len(self.routine["code"]) if self.routine else 0

    def DefineLabel(self, label, macroScope=None):
        if label.startswith("$"):
            self.SetSymbol(self.LocalKey(label[1:]), self.LabelValue())
            return
        if not self.asect:
            self.scope = self.scope + 1 if isinstance(self.scope, int) else self.scope
        self.SetSymbol(Name(label), self.LabelValue())

    def LabelValue(self):
        if self.asect:
            return Value(self.alc)
        if self.routine is None:
            raise AsmError("code before the first .PROC")
        if self.absolute:
            return Value(self.org + len(self.routine["code"]))
        return Value(len(self.routine["code"]), "rel")

    def LocalKey(self, digits):
        if digits.startswith("@"):                                              # A macro's argument.
            return "$" + digits[1:]
        s = self.scope
        tag = "m%d" % s[1] if isinstance(s, tuple) else str(s)
        return "${0}@{1}".format(tag, int(digits))

    def Symbols(self):
        return self.routine["symbols"] if self.routine is not None else self.globals

    def SetSymbol(self, name, value):
        table = self.Symbols()
        if name in table and not name.startswith("$") and table[name].kind != "undef":
            if self.pass_ == 1 and name not in ("",):
                raise AsmError(name + " defined twice")
        if name not in table:
            self.Order(name)
        table[name] = value
        if self.pass_ == 1 and self.routine is not None:
            self.labels[(len(self.routines), name)] = value

    def Order(self, name):
        if self.routine is not None:
            self.routine["order"].append(name)
        else:
            self.globalOrder.append(name)

    def Lookup(self, name):
        if self.routine is not None and name in self.routine["symbols"]:
            return self.routine["symbols"][name]
        if name in self.globals:
            return self.globals[name]
        if self.routine is not None:
            self.Order(name)
            later = self.labels.get((len(self.routines), name))
            if later is not None:
                return Value(later.value, later.kind, later.sym, True)
        if self.pass_ == 1:
            return Value(0, "rel" if self.routine is not None else "abs", None, True)
        raise AsmError(name + " is not defined")

    # ---------------------------------------------------------------------------------------
    #                                     Operations
    # ---------------------------------------------------------------------------------------

    def Operation(self, label, op, operands):
        o = op.lower()
        if o.startswith("."):
            return self.Directive(label, o, operands)
        if self.routine is None:
            raise AsmError("code before the first .PROC")
        if self.asect:
            raise AsmError("code in an absolute section")
        if len(self.routine["code"]) & 1:
            raise AsmError("an instruction on an odd address")
        args = self.SplitOperands(operands)
        def need(n):
            if len(args) != n:
                raise AsmError("{0} takes {1} operand(s)".format(op, n))
        if o in TWO:
            need(2)
            s, sw = self.General(args[0])
            d, dw = self.General(args[1])
            self.Word(TWO[o] | d << 6 | s)
            self.Extra(sw)
            self.Extra(dw)
        elif o in JUMP:
            need(1)
            target = self.Expression(args[0])
            here = self.Here()
            if self.pass_ == 2:
                if target.kind == "ext" or (target.kind == "abs") != (self.absolute or False):
                    if not (self.absolute and target.kind == "abs"):
                        raise AsmError("jump to a value not in this routine")
                where = target.value - (self.org if self.absolute else 0)
                disp = (where - (here + 2)) // 2
                if disp < -128 or disp > 127 or (where - here) & 1:
                    raise AsmError("jump out of range")
            else:
                disp = 0
            self.Word(JUMP[o] | (disp & 0xFF))
        elif o in CRUBIT:
            need(1)
            v = self.Absolute(args[0])
            if self.pass_ == 2 and not -128 <= self.Signed(v) <= 127:
                raise AsmError("CRU bit out of range")
            self.Word(CRUBIT[o] | (v & 0xFF))
        elif o in TOREG:
            need(2)
            s, sw = self.General(args[0])
            self.Word(TOREG[o] | self.Register(args[1]) << 6 | s)
            self.Extra(sw)
        elif o in COUNT:
            need(2)
            s, sw = self.General(args[0])
            c = self.Absolute(args[1])
            if self.pass_ == 2 and not 0 <= c <= 16:
                raise AsmError("count out of range")
            self.Word(COUNT[o] | (c & 15) << 6 | s)
            self.Extra(sw)
        elif o in SHIFT:
            need(2)
            r = self.Register(args[0])
            c = self.Absolute(args[1])
            if self.pass_ == 2 and not 0 <= c <= 15:
                raise AsmError("shift count out of range")
            self.Word(SHIFT[o] | c << 4 | r)
        elif o in ONE:
            need(1)
            s, sw = self.General(args[0])
            self.Word(ONE[o] | s)
            self.Extra(sw)
        elif o in IMMEDIATE:
            need(2)
            self.Word(IMMEDIATE[o] | self.Register(args[0]))
            self.ValueWord(self.Expression(args[1]))
        elif o in REGONLY:
            need(1)
            self.Word(REGONLY[o] | self.Register(args[0]))
        elif o in IMMONLY:
            need(1)
            self.Word(IMMONLY[o])
            self.ValueWord(self.Expression(args[0]))
        elif o in NONE:
            if args:
                raise AsmError(op + " takes no operands")
            self.Word(NONE[o])
        else:
            raise AsmError("unknown op-code " + op)

    def Register(self, text):
        v = self.Expression(text)
        if v.kind != "abs" or not 0 <= v.value <= 15:
            if self.pass_ == 2 or not v.forward:
                raise AsmError("not a register : " + text)
            return 0
        return v.value

    def General(self, text):
        """A general address : (its 6 bit field, the extra word's Value or None)."""
        t = text.strip()
        m = re.fullmatch(r"\*\s*(.+?)\s*(\+?)", t)
        if m:
            return (0x30 if m.group(2) else 0x10) | self.Register(m.group(1)), None
        if t.startswith("@"):
            t = t[1:].strip()
            m = re.fullmatch(r"(.*)\(\s*([^()]+)\s*\)", t)
            if m and not m.group(1).rstrip().endswith(("+", "-", "*", "/", "&", "!", "^")):
                r = self.Register(m.group(2))
                if r == 0:
                    raise AsmError("R0 can not index")
                return 0x20 | r, self.Expression(m.group(1))
            return 0x20, self.Expression(t)
        v = self.Expression(t)
        if v.kind == "abs" and 0 <= v.value <= 15 and not v.forward:
            return v.value, None
        return 0x20, v                                                          # A bare address.

    def Absolute(self, text):
        v = self.Expression(text)
        if v.kind != "abs" and self.pass_ == 2:
            raise AsmError("must be absolute : " + text)
        return v.value

    def Signed(self, v):
        return v - 0x10000 if v & 0x8000 else (v - 0x100 if v > 127 and v < 256 else v)

    # ---------------------------------------------------------------------------------------
    #                                   Code and relocation
    # ---------------------------------------------------------------------------------------

    def Word(self, w):
        self.routine["code"] += struct.pack(">H", w & 0xFFFF)

    def Extra(self, v):
        if v is not None:
            self.ValueWord(v)

    def ValueWord(self, v):
        """A word holding a value : recorded for relocation and linking."""
        r = self.routine
        at = len(r["code"])
        if v.kind == "rel":
            if not self.absolute:
                r["reloc"].setdefault(PROCREL, []).append(at)
        elif v.kind == "ext":
            kind, name = v.sym
            r["refs"].setdefault((kind, name), []).append(at)
            if kind == GLOBREF:
                r["reloc"].setdefault(SEGREL, []).append(at)
            elif kind in (PUBLREF, PRIVREF):
                r["reloc"].setdefault(BASEREL, []).append(at)
            elif kind == INTERPREL:
                r["reloc"].setdefault(INTERPREL, []).append(at)
        self.Word(v.value)

    # ---------------------------------------------------------------------------------------
    #                                     Directives
    # ---------------------------------------------------------------------------------------

    def Directive(self, label, o, operands):
        args = self.SplitOperands(operands)
        if o in (".proc", ".func", ".relproc", ".relfunc"):
            if self.routine is not None:
                self.EndRoutine()
            name = Name(args[0])
            words = self.Absolute(args[1]) if len(args) > 1 else 0
            self.routine = { "name": name, "words": words, "func": o in (".func", ".relfunc"),
                             "rel": o.startswith(".rel"), "code": bytearray(), "symbols": {},
                             "order": [], "reloc": {}, "refs": {}, "defs": [name], "privates": {} }
            self.Order(name)
            self.routine["symbols"][name] = Value(0, "rel")
            self.scope = self.scope + 1 if isinstance(self.scope, int) else self.scope
        elif o == ".end":
            if self.routine is not None:
                self.EndRoutine()
            self.ended = True
        elif o == ".equ":
            if not label or label.startswith("$"):
                raise AsmError(".EQU needs a label")
            v = self.Expression(operands)
            if self.asect and v.kind != "abs":
                raise AsmError(".EQU in an absolute section must be absolute")
            self.SetSymbol(Name(label), v)
        elif o == ".word":
            for a in args or [""]:
                if self.asect:
                    self.alc += 2
                else:
                    self.Data()
                    if len(self.routine["code"]) & 1:
                        raise AsmError(".WORD on an odd address")
                    self.ValueWord(self.Expression(a))
        elif o == ".byte":
            for a in args or [""]:
                if self.asect:
                    self.alc += 1
                    continue
                self.Data()
                v = self.Expression(a)
                if v.kind != "abs" and self.pass_ == 2:
                    raise AsmError(".BYTE must be absolute")
                self.routine["code"].append(v.value & 0xFF)
        elif o == ".block":
            n = self.Absolute(args[0]) if args else 0
            fill = self.Absolute(args[1]) if len(args) > 1 else 0
            if self.asect:
                self.alc += n
            else:
                self.Data()
                self.routine["code"] += bytes([fill & 0xFF]) * n
        elif o == ".ascii":
            m = re.fullmatch(r'"((?:[^"]|"")*)"', operands.strip())
            if not m:
                raise AsmError(".ASCII needs a string")
            text = m.group(1).replace('""', '"').encode("latin-1")
            if self.asect:
                self.alc += len(text)
            else:
                self.Data()
                self.routine["code"] += text
        elif o == ".align":
            n = self.Absolute(args[0])
            if self.asect:
                while self.alc % n:
                    self.alc += 1
            else:
                self.Data()
                while len(self.routine["code"]) % n:
                    self.routine["code"].append(0)
        elif o == ".org":
            v = self.Expression(args[0])
            if self.asect:
                self.alc = v.value
            else:
                self.Data()
                target = v.value - (self.org if self.absolute else 0)
                if v.kind == "abs" and not self.absolute and len(self.routine["code"]) == 0:
                    raise AsmError(".ORG with an absolute value needs .ABSOLUTE")
                while len(self.routine["code"]) < target:
                    self.routine["code"].append(0)
        elif o == ".radix":
            self.radix = int(args[0].rstrip("."), 10)
        elif o == ".def":
            self.Data(code=False)
            for a in args:
                self.routine["defs"].append(Name(a))
        elif o in (".ref", ".public", ".const"):
            kind = { ".ref": GLOBREF, ".public": PUBLREF, ".const": CONSTREF }[o]
            for a in args:
                self.External(Name(a), kind)
        elif o == ".private":
            for a in args:
                name, _, words = a.partition(":")
                self.External(Name(name), PRIVREF)
                self.Symbols()[Name(name)].words = int(words) if words else 1
        elif o == ".asect":
            self.asect, self.alc = True, 0
        elif o == ".psect":
            self.asect = False
        elif o == ".absolute":
            if self.routine is not None:
                raise AsmError(".ABSOLUTE after the first routine")
            self.absoluteFile = True
        elif o in (".title", ".pageheight", ".list", ".nolist", ".page", ".asciilist", ".noasciilist",
                   ".condlist", ".nocondlist", ".macrolist", ".nomacrolist", ".patchlist", ".nopatchlist",
                   ".narrowpage", ".nosymtable"):
            pass
        else:
            raise AsmError("unknown directive " + o)

    @property
    def absolute(self):
        return getattr(self, "absoluteFile", False)

    @property
    def org(self):
        return 0

    def Data(self, code=True):
        if self.routine is None:
            raise AsmError("must be inside a routine")

    def External(self, name, kind):
        table = self.Symbols()
        if name not in table:
            self.Order(name)
        table[name] = Value(0, "ext", (kind, name))

    def EndRoutine(self):
        r = self.routine
        if len(r["code"]) & 1:
            r["code"].append(0)
        if self.pass_ == 2:
            for d in r["defs"]:
                v = r["symbols"].get(d)
                if v is None or v.kind != "rel":
                    raise AsmError(".DEF " + d + " is not a label in " + r["name"])
        self.routines.append(r)
        self.routine = None

    # ---------------------------------------------------------------------------------------
    #                                    Expressions
    # ---------------------------------------------------------------------------------------

    def Condition(self, text):
        m = re.match(r'^(.*?)\s*(<>|=)\s*(.*)$', text)
        if m and "<>" not in m.group(1) and not re.fullmatch(r"\s*<.*>\s*", text):
            a, b = m.group(1).strip(), m.group(3).strip()
            if a.startswith('"') or b.startswith('"'):
                equal = a.strip('"') == b.strip('"')
            else:
                equal = self.Expression(a).value == self.Expression(b).value
            return equal if m.group(2) == "=" else not equal
        return self.Expression(text).value != 0

    TOKEN = re.compile(r'\s*(\.OR\b|\.AND\b|\.XOR\b|\.NOT\b|\.MOD\b|\.INTERP\b|//|"(?:[^"]|"")*"|\$\d+|\$@[^@]+@\d+|'
                       r'[A-Za-z_][A-Za-z0-9_]*|[0-9][0-9A-Fa-f]*[HhQqTt.]?|\$|[-+*/%!&^~<>])', re.I)

    def Expression(self, text):
        text = text.strip()
        if not text:
            return Value(0)
        self.tokens = []
        pos = 0
        while pos < len(text):
            m = self.TOKEN.match(text, pos)
            if not m or m.end() == pos:
                if text[pos:].strip() == "":
                    break
                raise AsmError("bad expression : " + text)
            self.tokens.append(m.group(1))
            pos = m.end()
        self.tokens.append(None)
        self.at = 0
        v = self.Chain(None)
        if self.tokens[self.at] is not None:
            raise AsmError("bad expression : " + text)
        return v

    def Chain(self, close):
        v = self.Term()
        while True:
            t = self.tokens[self.at]
            if t is None or t == close:
                return v
            op = t.upper()
            op = { ".OR": "!", ".AND": "&", ".XOR": "^", ".MOD": "%" }.get(op, op)
            if op not in ("+", "-", "*", "/", "//", "%", "!", "&", "^"):
                raise AsmError("bad operator " + t)
            self.at += 1
            v = self.Combine(v, op, self.Term())

    def Term(self):
        t = self.tokens[self.at]
        if t is None:
            raise AsmError("expression ends early")
        self.at += 1
        u = t.upper()
        if t == "<":
            v = self.Chain(">")
            if self.tokens[self.at] != ">":
                raise AsmError("missing >")
            self.at += 1
            return v
        if t in ("-", "+", "~") or u == ".NOT":
            v = self.Term()
            if v.kind != "abs" and t != "+":
                raise AsmError("unary operator on an address")
            return Value(-v.value if t == "-" else (~v.value if t != "+" else v.value), "abs", None, v.forward)
        if t == "$":
            return self.LabelValue() if (self.routine or self.asect) else Value(0)
        if t.startswith("$"):
            key = self.LocalKey(t[1:]) if not t.startswith("$@") else "$" + t[2:]
            return self.Lookup(key)
        if t.startswith('"'):
            s = t[1:-1].replace('""', '"').encode("latin-1")
            if len(s) > 2:
                raise AsmError("character constant too long")
            v = 0
            for ch in s:
                v = v << 8 | ch
            return Value(v)
        if u == ".INTERP":
            return Value(0, "ext", (INTERPREL, ".INTERP"))
        if t[0].isdigit():
            return Value(self.Number(t))
        return self.Lookup(Name(t))

    def Number(self, t):
        u = t.upper()
        bases = { "H": 16, "Q": 8, "T": 2, ".": 10 }
        if u[-1] in bases and not (self.radix == 16 and u[-1] in "ABCDEF"):
            return int(u[:-1], bases[u[-1]]) & 0xFFFF
        return int(u, self.radix) & 0xFFFF

    def Combine(self, a, op, b):
        fwd = a.forward or b.forward
        if op == "+":
            if a.kind != "abs" and b.kind != "abs":
                raise AsmError("two addresses added")
            k = a if a.kind != "abs" else b
            return Value(a.value + b.value, k.kind, k.sym, fwd)
        if op == "-":
            if b.kind == "abs":
                return Value(a.value - b.value, a.kind, a.sym, fwd)
            if a.kind == b.kind == "rel":
                return Value(a.value - b.value, "abs", None, fwd)
            raise AsmError("can not subtract that address")
        if a.kind != "abs" or b.kind != "abs":
            if self.pass_ == 2 or not fwd:
                raise AsmError("operator " + op + " on an address")
            return Value(0, "abs", None, True)
        x, y = a.value, b.value
        sx = x - 0x10000 if x & 0x8000 else x
        sy = y - 0x10000 if y & 0x8000 else y
        if op in ("/", "//", "%") and y == 0:
            if self.pass_ == 1:
                return Value(0, "abs", None, True)
            raise AsmError("divide by zero")
        r = { "*": lambda: x * y, "/": lambda: int(sx / sy), "//": lambda: x // y, "%": lambda: x % y,
              "!": lambda: x | y, "&": lambda: x & y, "^": lambda: x ^ y }[op]()
        return Value(r, "abs", None, fwd)

    # ---------------------------------------------------------------------------------------
    #                                     The code file
    # ---------------------------------------------------------------------------------------

    def CodeFile(self):
        if not self.routines:
            raise AsmError("no routines")
        seg = bytearray(22)                                                     # The header,
        procs = []                                                              # filled in below.
        for r in self.routines:
            seg += b"\0\0"                                                      # EXITIC
            entry = len(seg)
            seg += b"\xff\xff"                                                  # DATASIZE
            base = len(seg)
            seg += r["code"]
            r["base"] = base
            # The relocation list : RelocEnd, then the sublists, ProcRel lowest.
            seg += b"\0\0"                                                      # RelocEnd : one word.
            for kind in (PROCREL, INTERPREL, BASEREL, SEGREL):
                pointers = r["reloc"].get(kind)
                if not pointers:
                    continue
                for p in sorted(pointers):
                    seg += struct.pack(">H", base + p)
                seg += struct.pack(">HBB", len(pointers), kind, 0)
            top = len(seg) - 2
            struct.pack_into(">H", seg, entry - 2, top // 2)
            procs.append(entry)
        for entry in reversed(procs):                                           # The dictionary.
            seg += struct.pack(">H", entry // 2)
        dictionary = len(seg)
        seg += struct.pack(">H", len(procs))
        struct.pack_into(">HH8sHHHHH", seg, 0, dictionary // 2, 0, b" " * 8, 1, 0, 0, 0, 0)
        words = len(seg) // 2
        blocks = (len(seg) + BLOCK - 1) // BLOCK
        name = self.routines[0]["name"].ljust(8).encode("latin-1")
        relocatable = all(r["rel"] for r in self.routines)
        d = bytearray(BLOCK)
        struct.pack_into(">HH", d, 0, 1, words)
        for i in range(16):
            d[64 + i * 8:72 + i * 8] = name if i == 0 else b" " * 8
        struct.pack_into(">H", d, 192, 4 | 0x100 | (0x200 if relocatable else 0))   # Seprt_Seg, linker info
        struct.pack_into(">H", d, 256, 1 | 9 - 1 << 8 | 4 << 13)                  # M_9900, IV
        d[288:296] = name
        struct.pack_into(">H", d, 510, 1)
        out = d + seg + bytes(blocks * BLOCK - len(seg)) + self.LinkerInfo()
        return bytes(out)

    def LinkerInfo(self):
        records = bytearray()
        def record(name, kind, *fields):
            nonlocal records
            records += name.ljust(8).encode("latin-1") + struct.pack(">H", kind) + \
                struct.pack(">3H", *(list(fields) + [0, 0, 0])[:3])
        for n, r in enumerate(self.routines):
            refs = { (k, nm): p for (k, nm), p in r["refs"].items() }
            emitted = set()
            for name in self.LinkerOrder(r):
                if name == r["name"] and name not in emitted:
                    record(name, SEPFUNC if r["func"] else SEPPROC, n + 1, r["words"], 1 if r["rel"] else 0)
                if name in r["defs"] and name not in emitted:
                    record(name, GLOBDEF, n + 1, r["symbols"][name].value)
                for kind in (GLOBREF, PUBLREF, PRIVREF, CONSTREF):
                    pointers = refs.get((kind, name))
                    if pointers and (kind, name) not in emitted:
                        v = r["symbols"].get(name)
                        if kind == PRIVREF:
                            record(name, kind, 0, len(pointers), getattr(v, "words", 1))
                        else:
                            record(name, kind, 0, len(pointers))
                        ptrs = [r["base"] + p for p in sorted(pointers, reverse=True)]
                        ptrs += [0] * (-len(ptrs) % 8)
                        records += struct.pack(">%dH" % len(ptrs), *ptrs)
                        emitted.add((kind, name))
                emitted.add(name)
        record("", EOFMARK)
        return bytes(records) + bytes(-len(records) % BLOCK)

    def LinkerOrder(self, r):
        """The order of a routine's names in its linker information : TI's assembler walks its
        symbol table ; the names in the order they were first seen."""
        seen = []
        for name in r["order"]:
            if name not in seen:
                seen.append(name)
        return seen

    # ---------------------------------------------------------------------------------------
    #                                     The listing
    # ---------------------------------------------------------------------------------------

    def Listing(self):
        out = []
        for lc, code, line in self.listing:
            for i in range(0, max(len(code), 1), 6):                          # 3 words a line.
                part = code[i:i + 6]
                words = " ".join(part[j:j + 2].hex().upper() for j in range(0, len(part), 2))
                out.append("{0:04X}| {1:<15} {2}".format(lc + i, words, line if i == 0 else ""))
        return "\n".join(out) + "\n"

# *******************************************************************************************
#
#                                     .TEXT files
#
# *******************************************************************************************

def TextToPlain(data):
    """A p-System text file (a 1024 byte header, pages of lines, DLE indents) as plain text."""
    out = bytearray()
    i = 1024
    while i < len(data):
        b = data[i]
        if b == 16 and i + 1 < len(data):
            out += b" " * max(0, data[i + 1] - 32)
            i += 2
            continue
        if b == 13:
            out += b"\n"
        elif b != 0:
            out.append(b)
        i += 1
    return bytes(out)

def Main(args):
    if len(args) < 2:
        print(__doc__ or "ucsdasm.py <source> <output.CODE> [-l <listing>] [-I <folder>]...")
        return 1
    source, output = args[0], args[1]
    listing, folders = None, []
    rest = args[2:]
    while rest:
        if rest[0] == "-l":
            listing = rest[1]
        elif rest[0] == "-I":
            folders.append(rest[1])
        else:
            print("unknown option " + rest[0])
            return 1
        rest = rest[2:]
    asm = Assembler(folders)
    try:
        code = asm.Assemble(source)
    except AsmError as e:
        print("{0} : {1}".format(getattr(asm, "where", source), e))
        return 1
    open(output, "wb").write(code)
    if listing:
        open(listing, "w").write(asm.Listing())
    print("{0} : {1} routines, {2} bytes".format(os.path.basename(source), len(asm.routines), len(code)))
    return 0

if __name__ == "__main__":
    sys.exit(Main(sys.argv[1:]))
