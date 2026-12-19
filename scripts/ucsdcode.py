#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      ucsdcode.py
#       Purpose :   Shows a UCSD p-System (IV.0) code file, or compares two
#       Date :      19th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       ucsdcode.py dump <file.CODE>
#       ucsdcode.py compare <file.CODE> <file.CODE>
#
#       dump : the segment dictionary, each segment's routines and relocation lists, and its
#       linker information.
#
#       compare : the same in all that is used : the dictionary (but the copyright note), the
#       segments' bytes, their INTERFACE text, segment reference lists and linker information. Not compared,
#       as TI's tools leave whatever was in their buffers there : the rest of a segment's last
#       block, and the unused words of the linker information's pointer records. The order
#       of the linker information's records, and of the pointers in a linked segment's
#       relocation list, is reported but is not a difference : the Linker does not depend on
#       it (TI's assembler writes the records in the order of its symbol table).
#       Exit status 0 if they are the same.
#
# *******************************************************************************************

import struct, sys

BLOCK = 512
LITYPES = ["EOFMark", "GlobRef", "PublRef", "PrivRef", "ConstRef", "GlobDef", "PublDef", "ConstDef",
           "ExtProc", "ExtFunc", "SepProc", "SepFunc"]
SEGTYPES = ["No_Seg", "Prog_Seg", "Unit_Seg", "Proc_Seg", "Seprt_Seg"]
RELOCTYPES = ["RelocEnd", "SegRel", "BaseRel", "InterpRel", "ProcRel"]

def W(data, offset):
    return struct.unpack_from(">H", data, offset)[0]

def Segments(data):
    """Each used dictionary entry : a dictionary of its fields, code and linker information."""
    out = []
    for i in range(16):
        addr, length = struct.unpack_from(">HH", data, i * 4)
        misc = W(data, 192 + i * 2)
        if misc & 7 == 0 and addr == 0 and length == 0:
            continue
        s = { "slot": i, "addr": addr, "length": length, "name": data[64 + i * 8:72 + i * 8].decode("latin-1"),
              "misc": misc, "type": misc & 7, "text": W(data, 224 + i * 2), "info": W(data, 256 + i * 2),
              "family": data[288 + i * 8:296 + i * 8] }
        refs = W(data, 288 + i * 8 + 2) if s["type"] in (1, 2) else 0
        s["code"] = data[addr * BLOCK:addr * BLOCK + length * 2]
        s["refs"] = data[addr * BLOCK + length * 2:addr * BLOCK + (length + refs) * 2]
        textSize = W(data, 288 + i * 8 + 6) if s["type"] == 2 else 0
        s["interface"] = data[s["text"] * BLOCK:(s["text"] + textSize) * BLOCK] if textSize else b""
        s["linker"] = []
        if misc & 0x100:
            o = (addr + (length + refs + 255) // 256) * BLOCK
            while o + 16 <= len(data):
                name = data[o:o + 8]
                kind = W(data, o + 8)
                fields = struct.unpack_from(">3H", data, o + 10)
                o += 16
                if kind == 0:
                    break
                pointers = ()
                if kind in (1, 2, 3, 4):
                    n = (fields[1] + 7) // 8 * 8
                    pointers = struct.unpack_from(">%dH" % n, data, o)[:fields[1]]
                    o += n * 2
                    fields = fields[:3] if kind == 3 else fields[:2]
                s["linker"].append((name, kind, fields, tuple(pointers)))
        out.append(s)
    return out

def RelocList(code, top):
    """The sublists of a relocation list from its top : [(type, data segment, [pointers])]."""
    lists = []
    while top >= 2 and W(code, top) != 0:
        kind, seg, size = code[top], code[top + 1], W(code, top - 2)
        lists.append((kind, seg, [W(code, top - 4 - 2 * i) for i in range(size)]))
        top -= 4 + 2 * size
    return lists, top

def Dump(path):
    data = open(path, "rb").read()
    print("{0} : {1} bytes".format(path, len(data)))
    for s in Segments(data):
        info = s["info"]
        print("segment {0} {1!r} : block {2}, {3} words, {4}, segment {5}, machine {6}, version {7}{8}{9}".format(
            s["slot"], s["name"], s["addr"], s["length"], SEGTYPES[s["type"]] if s["type"] < 5 else s["type"],
            info & 0xFF, (info >> 8) & 15, info >> 13, ", linker information" if s["misc"] & 0x100 else "",
            ", relocatable" if s["misc"] & 0x200 else ""))
        code = s["code"]
        if len(code) < 22:
            continue
        d = W(code, 0) * 2
        n = W(code, d) if d + 2 <= len(code) else 0
        for p in range(1, n + 1):
            e = W(code, d - 2 * p) * 2
            if e == 0:
                print("  routine {0:3} : none (EXTERNAL)".format(p))
                continue
            size = W(code, e)
            print("  routine {0:3} : at {1:04X}, data size {2}".format(p, e, "native" if size == 0xFFFF else size))
            if size == 0xFFFF and W(code, e - 2):
                lists, _ = RelocList(code, W(code, e - 2) * 2)
                for kind, seg, pointers in lists:
                    print("      {0} : {1}".format(RELOCTYPES[kind], " ".join("%04X" % p for p in sorted(pointers))))
        if W(code, 2):
            lists, _ = RelocList(code, W(code, 2) * 2)
            for kind, seg, pointers in lists:
                print("  relocation {0}{1} : {2} pointers".format(RELOCTYPES[kind], " (data segment %d)" % seg if kind == 2 else "", len(pointers)))
        for name, kind, fields, pointers in s["linker"]:
            print("  {0:<8} {1:<8} {2}{3}".format(name.decode("latin-1"), LITYPES[kind], " ".join(str(f) for f in fields),
                                                   (" : " + " ".join("%04X" % p for p in pointers)) if pointers else ""))

def Canonical(s):
    """A segment's code with a linked segment's relocation list as sets."""
    code = s["code"]
    if len(code) < 4 or W(code, 2) == 0:
        return code, None
    lists, bottom = RelocList(code, W(code, 2) * 2)
    body = bytearray(code[:bottom])
    body[2:4] = b"\0\0"
    return bytes(body), sorted((k, g, tuple(sorted(p))) for k, g, p in lists)

def Compare(a, b):
    da, db = open(a, "rb").read(), open(b, "rb").read()
    same = True
    def differ(what):
        nonlocal same
        same = False
        print("different : " + what)
    head = lambda d: d[:432] + d[510:512]
    if head(da) != head(db):
        differ("the segment dictionary, at " + " ".join("%03X" % i for i in range(512)
                                                          if da[i] != db[i] and not 432 <= i < 510)[:60])
    sa, sb = Segments(da), Segments(db)
    for x, y in zip(sa, sb):
        name = x["name"].strip()
        if x["code"] != y["code"]:
            cx, cy = Canonical(x), Canonical(y)
            if cx[0] != cy[0]:
                at = next((i for i in range(min(len(cx[0]), len(cy[0]))) if cx[0][i] != cy[0][i]), min(len(cx[0]), len(cy[0])))
                differ("{0} : the code, from {1:04X}".format(name, at))
            elif cx[1] != cy[1]:
                differ(name + " : the relocation list")
            else:
                print("{0} : the relocation list's pointers in another order".format(name))
        if x["interface"] != y["interface"]:
            differ(name + " : the INTERFACE text")
        if x["refs"] != y["refs"]:
            differ(name + " : the segment reference list")
        if x["linker"] != y["linker"]:
            if sorted(x["linker"]) == sorted(y["linker"]):
                print("{0} : the linker information's records in another order".format(name))
            else:
                differ(name + " : the linker information")
    if len(sa) != len(sb):
        differ("the number of segments")
    print("{0} and {1} : {2}".format(a, b, "the same" if same else "DIFFERENT"))
    return 0 if same else 1

def Main(args):
    if len(args) == 2 and args[0] == "dump":
        Dump(args[1])
        return 0
    if len(args) == 3 and args[0] == "compare":
        return Compare(args[1], args[2])
    print("ucsdcode.py dump <file.CODE> | compare <file.CODE> <file.CODE>")
    return 1

if __name__ == "__main__":
    sys.exit(Main(sys.argv[1:]))
