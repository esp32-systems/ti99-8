#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      ucsdlink.py
#       Purpose :   The UCSD p-System (IV.0) linker, in Python : a compiled host (a program or
#                   unit with EXTERNAL routines) and assembled code files (ucsdasm.py), linked
#                   into one code file
#       Date :      19th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       ucsdlink.py <host.CODE> <library.CODE>... -o <output.CODE>
#
#       As TI's Linker ("UCSD p-System Assembler / Linker", 1041569-1, Part B ; the code file
#       format from UCSD's "Internal Architecture", 2232400) :
#
#       - each EXTERNAL routine of the host (its linker information's ExtProc / ExtFunc) is
#         found as a .PROC / .FUNC (SepProc / SepFunc) in the libraries, its parameter words
#         checked, and its body copied into the host's segment, where its dictionary was ;
#         the routines they need through .REF (another routine's .DEF) come too, numbered
#         after the host's. The libraries' routines go in the order of the libraries, each in
#         its own order ;
#       - the references are filled in : .REF with the label's offset in the segment, .PUBLIC
#         with the variable's (2 * its word offset + 8), .CONST with the constant's value,
#         .PRIVATE with space added to the host's data segment ;
#       - one relocation list, after the routine dictionary : each routine's ProcRel sublists
#         become SegRel, .REF's too ; .PUBLIC and .PRIVATE are BaseRel, on the host's data
#         segment ;
#       - the segment loses its linker information, and is M_9900, not relocatable unless all
#         the routines were .RELPROC / .RELFUNC.
#
#       The other segments of the host file are copied as they are.
#
# *******************************************************************************************

import os, struct, sys

BLOCK = 512
EOFMARK, GLOBREF, PUBLREF, PRIVREF, CONSTREF, GLOBDEF, PUBLDEF, CONSTDEF, EXTPROC, EXTFUNC, \
    SEPPROC, SEPFUNC = range(12)
RELOCEND, SEGREL, BASEREL, INTERPREL, PROCREL = range(5)
NO_SEG, PROG_SEG, UNIT_SEG, PROC_SEG, SEPRT_SEG = range(5)

class LinkError(Exception):
    pass

def W(data, offset):
    return struct.unpack_from(">H", data, offset)[0]

# *******************************************************************************************
#
#                                       Code files
#
# *******************************************************************************************

class Segment:
    """One segment of a code file, from its dictionary entry."""
    def __init__(self, data, i):
        self.addr, self.length = struct.unpack_from(">HH", data, i * 4)
        self.name = data[64 + i * 8:72 + i * 8].decode("latin-1")
        self.misc = W(data, 192 + i * 2)
        self.text = W(data, 224 + i * 2)
        self.info = W(data, 256 + i * 2)
        self.family = bytes(data[288 + i * 8:296 + i * 8])
        self.type = self.misc & 7
        self.hasLink = (self.misc >> 8) & 1
        principal = self.type in (PROG_SEG, UNIT_SEG)
        self.dataSize, self.segRefs, self.maxSeg, self.textSize = \
            struct.unpack(">4H", self.family) if principal else (0, 0, 0, 0)
        self.code = bytearray(data[self.addr * BLOCK:self.addr * BLOCK + self.length * 2])
        self.refList = data[self.addr * BLOCK + self.length * 2:self.addr * BLOCK + (self.length + self.segRefs) * 2]
        self.interface = data[self.text * BLOCK:(self.text + self.textSize) * BLOCK] if self.textSize else b""
        self.linker = []
        if self.hasLink:
            o = (self.addr + (self.length + self.segRefs + 255) // 256) * BLOCK
            while o + 16 <= len(data):
                name = data[o:o + 8].decode("latin-1").rstrip()
                kind, a, b, c = struct.unpack_from(">4H", data, o + 8)
                o += 16
                if kind == EOFMARK:
                    break
                pointers = []
                if kind in (GLOBREF, PUBLREF, PRIVREF, CONSTREF):
                    n = (b + 7) // 8 * 8
                    pointers = list(struct.unpack_from(">%dH" % n, data, o))[:b]
                    o += n * 2
                self.linker.append((name, kind, a, b, c, pointers))

    def Routines(self):
        """The routine dictionary : number -> the byte offset of its DATASIZE word (0 : none)."""
        d = W(self.code, 0) * 2
        n = W(self.code, d)
        return d, { p: W(self.code, d - 2 * p) * 2 for p in range(1, n + 1) }

def ReadCodeFile(path):
    data = open(path, "rb").read()
    if len(data) < BLOCK or W(data, 510) != 1:
        raise LinkError(path + " : not a code file (or not the TMS9900's byte order)")
    if W(data, 416) != 0:
        raise LinkError(path + " : a dictionary of more than one block is not handled")
    segs = []
    for i in range(16):
        s = Segment(data, i)
        if s.type != NO_SEG and (s.addr or s.length):
            segs.append(s)
    return data, segs

# *******************************************************************************************
#
#                                   Assembled routines
#
# *******************************************************************************************

class Routine:
    """An assembled routine : its body (EXITIC, DATASIZE, code), relocation and links."""
    def __init__(self, seg, number, entry, records, library):
        code = seg.code
        self.library = library
        exitic = W(code, entry - 2) * 2
        self.relocs = []                                                        # (type, [offsets])
        o = exitic
        while W(code, o) != 0:
            kind, size = code[o], W(code, o - 2)
            self.relocs.append((kind, [W(code, o - 4 - 2 * i) for i in range(size)]))
            o -= 4 + 2 * size
        self.start = entry - 2                                                  # EXITIC
        self.body = bytearray(code[self.start:o])                               # to the relocation list.
        self.body[0:2] = b"\0\0"
        self.number = number
        self.name, self.func, self.words, self.rel = None, False, 0, False
        self.defs, self.refs = {}, []
        for name, kind, a, b, c, pointers in records:
            if kind in (SEPPROC, SEPFUNC) and a == number:
                self.name, self.func, self.words, self.rel = name, kind == SEPFUNC, b, c != 0
            elif kind == GLOBDEF and a == number:
                self.defs[name] = b                                             # From the code.
            elif kind in (GLOBREF, PUBLREF, PRIVREF, CONSTREF):
                mine = [p for p in pointers if self.Owns(p)]
                if mine:
                    self.refs.append((name, kind, c, mine))

    def Owns(self, p):
        return self.start + 4 <= p < self.start + len(self.body)

def Libraries(paths):
    """Every assembled routine in the libraries, in order."""
    routines = []
    for path in paths:
        _, segs = ReadCodeFile(path)
        for seg in segs:
            if seg.type != SEPRT_SEG or not seg.hasLink:
                continue
            _, entries = seg.Routines()
            for number in sorted(entries, key=lambda n: entries[n]):
                if entries[number]:
                    r = Routine(seg, number, entries[number], seg.linker, os.path.basename(path))
                    if r.name:
                        routines.append(r)
    return routines

# *******************************************************************************************
#
#                                       Linking
#
# *******************************************************************************************

def LinkSegment(host, routines):
    externals = [(name, kind, a, b) for name, kind, a, b, c, p in host.linker if kind in (EXTPROC, EXTFUNC)]
    publics = { name: a for name, kind, a, b, c, p in host.linker if kind == PUBLDEF }
    publicSeg = { name: b for name, kind, a, b, c, p in host.linker if kind == PUBLDEF }
    constants = { name: a for name, kind, a, b, c, p in host.linker if kind == CONSTDEF }
    dictionary, entries = host.Routines()
    count = max(entries) if entries else 0
    byName = {}
    for r in routines:
        byName.setdefault(r.name, r)
    # The routines wanted : the host's EXTERNALs, then what they .REF.
    wanted = {}
    for name, kind, number, words in externals:
        r = byName.get(name)
        if r is None:
            raise LinkError("{0} {1} undefined".format("Func" if kind == EXTFUNC else "Proc", name))
        if r.func != (kind == EXTFUNC):
            raise LinkError(name + " : a procedure and a function")
        if r.words != words:
            raise LinkError("{0} : {1} words of parameters, the host passes {2}".format(name, r.words, words))
        if entries.get(number):
            raise LinkError(name + " : routine {0} is not EXTERNAL".format(number))
        wanted[id(r)] = (r, number)
    definers = {}
    for r in routines:
        for d in r.defs:
            definers.setdefault(d, r)
    work = [r for r, n in wanted.values()]
    while work:
        r = work.pop()
        for name, kind, c, pointers in r.refs:
            if kind == GLOBREF:
                d = definers.get(name)
                if d is None:
                    raise LinkError("Global " + name + " undefined")
                if id(d) not in wanted:
                    count += 1
                    wanted[id(d)] = (d, count)
                    work.append(d)
    placed = [wanted[id(r)] for r in routines if id(r) in wanted]
    # The new segment : the host to its dictionary, then the routines.
    hostDictionaryStart = dictionary - 2 * len(entries)
    code = bytearray(host.code[:hostDictionaryStart])
    old = host.code
    relocations = { SEGREL: [], BASEREL: [], INTERPREL: [] }
    existing = W(old, 2) * 2                                                  # The host's own
    if existing:                                                              # relocation list.
        o = existing
        while W(old, o) != 0:
            kind, size = old[o], W(old, o - 2)
            relocations.setdefault(kind, []).extend(W(old, o - 4 - 2 * i) for i in range(size))
            o -= 4 + 2 * size
    where = {}
    for r, number in placed:
        where[id(r)] = len(code)
        code += r.body
    labels = {}
    for r, number in placed:
        for name, offset in r.defs.items():
            labels.setdefault(name, where[id(r)] + 4 + offset)
    dataSize = host.dataSize
    privates = {}
    for r, number in placed:
        base = where[id(r)] - r.start
        codeStart = where[id(r)] + 4
        for kind, pointers in r.relocs:
            for p in pointers:
                at = base + p
                if kind == PROCREL:                                             # Now seg-relative.
                    struct.pack_into(">H", code, at, (W(code, at) + codeStart) & 0xFFFF)
                    relocations[SEGREL].append(at)
                else:                                                           # SegRel (.REF),
                    relocations.setdefault(kind, []).append(at)                 # BaseRel, InterpRel.
        for name, kind, c, pointers in r.refs:
            for p in pointers:
                at = base + p
                if kind == GLOBREF:
                    add = labels[name]
                elif kind == PUBLREF:
                    if name not in publics:
                        raise LinkError("Public " + name + " undefined")
                    add = 2 * publics[name] + 8
                elif kind == PRIVREF:
                    key = (id(r), name)
                    if key not in privates:
                        privates[key] = dataSize + 1
                        dataSize += c or 1
                    add = 2 * privates[key] + 8
                else:
                    if name not in constants:
                        raise LinkError("Const " + name + " undefined")
                    struct.pack_into(">H", code, at, constants[name] & 0xFFFF)
                    continue
                struct.pack_into(">H", code, at, (W(code, at) + add) & 0xFFFF)
    # The routine dictionary.
    numbers = dict(entries)
    for r, number in placed:
        numbers[number] = where[id(r)] + 2
    total = max(numbers)
    for p in range(total, 0, -1):
        code += struct.pack(">H", numbers.get(p, 0) // 2)
    newDictionary = len(code)
    code += struct.pack(">H", total)
    # The relocation list : RelocEnd, then the sublists, BaseRel on top.
    dataSeg = next(iter(publicSeg.values()), host.info & 0xFF)
    code += b"\0\0"
    for kind in (INTERPREL, SEGREL, BASEREL):
        pointers = relocations.get(kind)
        if pointers:
            for p in sorted(pointers):
                code += struct.pack(">H", p)
            code += struct.pack(">HBB", len(pointers), kind, dataSeg if kind == BASEREL else 0)
    struct.pack_into(">HH", code, 0, newDictionary // 2, (len(code) - 2) // 2)
    host.code = code
    host.length = len(code) // 2
    host.hasLink = 0
    relocatable = all(r.rel for r, n in placed)
    host.misc = host.type | (0x200 if relocatable and host.misc & 0x200 else 0)
    host.info = (host.info & ~0x0F00) | 8 << 8                                  # M_9900
    host.dataSize = dataSize
    if host.type in (PROG_SEG, UNIT_SEG):
        host.family = struct.pack(">4H", dataSize, host.segRefs, host.maxSeg, host.textSize)
    return [r.name for r, n in placed]

def WriteCodeFile(original, segs, path):
    """The code file : the dictionary, then each segment (its interface text first)."""
    d = bytearray(BLOCK)                                                        # Unused entries : 0,
    for slot in range(16):                                                      # their names blank.
        d[64 + slot * 8:72 + slot * 8] = original[64 + slot * 8:72 + slot * 8]
    d[418:422] = original[418:422]                                              # Part numbers.
    note = original[432]                                                        # The copyright note,
    if note <= 77:                                                              # without what
        d[432:433 + note] = original[432:433 + note]                            # follows it.
    struct.pack_into(">H", d, 510, 1)
    out = bytearray(BLOCK)
    order = sorted(range(len(segs)), key=lambda i: segs[i].addr)
    for i in order:
        s = segs[i]
        if s.interface:
            s.text = len(out) // BLOCK
            out += s.interface
        s.addr = len(out) // BLOCK
        body = bytes(s.code) + bytes(s.refList)
        out += body + bytes(-len(body) % BLOCK)
        if s.hasLink:                                                           # Not linked here :
            raise LinkError(s.name + " still has linker information")           # (not handled)
    entries =[i for i in range(16) if W(original, 192 + i * 2) & 7 != NO_SEG and (W(original, i * 4) or W(original, i * 4 + 2))]
    for s, slot in zip(segs, entries):
        struct.pack_into(">HH", d, slot * 4, s.addr, s.length)
        struct.pack_into(">H", d, 192 + slot * 2, s.misc)
        struct.pack_into(">H", d, 224 + slot * 2, s.text)
        struct.pack_into(">H", d, 256 + slot * 2, s.info)
        d[288 + slot * 8:296 + slot * 8] = s.family
    out[:BLOCK] = d
    open(path, "wb").write(out)

def Main(args):
    if "-o" not in args or args.index("-o") + 1 >= len(args) or len(args) < 3:
        print("ucsdlink.py <host.CODE> <library.CODE>... -o <output.CODE>")
        return 1
    i = args.index("-o")
    output = args[i + 1]
    inputs = args[:i] + args[i + 2:]
    host, libraries = inputs[0], inputs[1:]
    try:
        data, segs = ReadCodeFile(host)
        routines = Libraries(libraries)
        linked = []
        for s in segs:
            if s.hasLink:
                if s.type == SEPRT_SEG:
                    raise LinkError("the host is an assembled file : link it into a compiled one")
                linked += LinkSegment(s, routines)
        WriteCodeFile(data, segs, output)
    except LinkError as e:
        print("ucsdlink : " + str(e))
        return 1
    print("{0} : linked {1}".format(os.path.basename(output), ", ".join(linked) if linked else "nothing"))
    return 0

if __name__ == "__main__":
    sys.exit(Main(sys.argv[1:]))
