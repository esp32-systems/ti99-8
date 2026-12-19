#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      ucsddisk.py
#       Purpose :   List, get and put files on a UCSD p-System volume in a TI disk image
#       Date :      19th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
#       ucsddisk.py <image> ls
#       ucsddisk.py <image> get <name> [local]       (a .TEXT file is turned into plain text)
#       ucsddisk.py <image> put <local> [name]       (a name ending .TEXT : plain text turned
#                                                     into the p-System's text file format)
#
#       The images are the TI-99/4A's p-System disks (90K, 256 byte sectors, as the emulator's
#       ti99_8/dskN.dsk) : block n (512 bytes) is sectors 2n and 2n+1. The directory is in
#       blocks 2-5, its words high byte first (the TMS9900's order) :
#
#           entry 0 (the volume)  first block, next block, kind 0, name (length, 7), last
#                                 block of the volume, file count, load time, date, 4 more
#           entries 1-77          first block, next block, kind, name (length, 15), bytes
#                                 used in the last block, date
#
#       A date word is month (bits 0-3), day (bits 4-8), year - 1900 (bits 9-15).
#       A text file : a 1024 byte header of zeros, then 1024 byte pages of lines, each line
#       ending with CR (13), a page padded with zeros ; leading spaces as DLE (16) and 32 + n.
#
# *******************************************************************************************
# *******************************************************************************************

import sys, struct, datetime

BLOCK = 512
DIRECTORY = 2 * BLOCK
ENTRY = 26
KINDS = { 0: "Volume", 1: "Bad", 2: "Code", 3: "Text", 4: "Info", 5: "Data", 6: "Graf", 7: "Foto", 8: "Secure" }

class Volume:
    def __init__(self, path):
        self.path = path
        self.image = bytearray(open(path, "rb").read())
        d = self.image[DIRECTORY:DIRECTORY + 4 * BLOCK]
        first, nextBlock, kind = struct.unpack(">HHH", d[0:6])
        n = d[6]
        self.name = d[7:7 + n].decode("ascii", "replace")
        self.blocks, self.count = struct.unpack(">HH", d[14:18])
        if kind != 0 or n == 0 or n > 7 or self.count > 77:
            raise ValueError("{0} : no p-System directory in block 2".format(path))
        self.files = []
        for i in range(self.count):
            e = d[ENTRY * (i + 1):ENTRY * (i + 2)]
            first, nextBlock, kind = struct.unpack(">HHH", e[0:6])
            n = e[6]
            last, date = struct.unpack(">HH", e[22:26])
            self.files.append({ "first": first, "next": nextBlock, "kind": kind & 0x0F,
                                "name": e[7:7 + n].decode("ascii", "replace"), "last": last, "date": date })

    def Save(self):
        d = bytearray(4 * BLOCK)
        d[0:ENTRY] = self.image[DIRECTORY:DIRECTORY + ENTRY]
        struct.pack_into(">H", d, 16, len(self.files))
        for i, f in enumerate(self.files):
            name = f["name"].encode("ascii")
            e = struct.pack(">HHHB", f["first"], f["next"], f["kind"], len(name)) + name.ljust(15, b"\0") + \
                struct.pack(">HH", f["last"], f["date"])
            d[ENTRY * (i + 1):ENTRY * (i + 2)] = e
        self.image[DIRECTORY:DIRECTORY + 4 * BLOCK] = d
        open(self.path, "wb").write(self.image)

    def Find(self, name):
        for f in self.files:
            if f["name"].upper() == name.upper():
                return f
        raise ValueError("{0} : not on {1}:".format(name, self.name))

    def Read(self, f):
        data = self.image[f["first"] * BLOCK:f["next"] * BLOCK]
        return bytes(data[:len(data) - BLOCK + f["last"]]) if f["next"] > f["first"] else b""

def DateText(w):
    month, day, year = w & 0x0F, (w >> 4) & 0x1F, w >> 9
    return "{0:2}-{1}-{2:02}".format(day, ["???", "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct",
                                               "Nov", "Dec", "???", "???", "???"][month], year % 100)

def TextToPlain(data):
    out = bytearray()
    for p in range(1024, len(data), 1024):                                          # (The header : the first 1024.)
        chunk = data[p:p + 1024]
        i = 0
        while i < len(chunk):
            c = chunk[i]
            if c == 0:
                break
            if c == 16 and i + 1 < len(chunk):
                out += b" " * max(chunk[i + 1] - 32, 0); i += 2; continue
            out.append(10 if c == 13 else c); i += 1
    return bytes(out)

def PlainToText(data):
    pages, page = [], bytearray()
    text = data.decode("ascii").replace("\r", "")
    for line in (text[:-1] if text.endswith("\n") else text).split("\n"):
        stripped = line.lstrip(" ")
        indent = len(line) - len(stripped)
        encoded = (bytes([16, 32 + indent]) if indent > 0 else b"") + stripped.encode("ascii") + b"\r"
        if len(page) + len(encoded) > 1023:
            pages.append(bytes(page.ljust(1024, b"\0"))); page = bytearray()
        page += encoded
    if page:
        pages.append(bytes(page.ljust(1024, b"\0")))
    return bytes(1024) + b"".join(pages)

def Main(args):
    if len(args) < 2:
        print(__doc__ if __doc__ else "ucsddisk.py <image> ls | get <name> [local] | put <local> [name]")
        return 1
    v = Volume(args[0])
    if args[1] == "ls":
        print("{0}: ({1} blocks)".format(v.name, v.blocks))
        used = 0
        for f in v.files:
            size = f["next"] - f["first"]; used += size
            print("  {0:<15} {1:4}  {2}  {3}".format(f["name"], size, DateText(f["date"]), KINDS.get(f["kind"], "?")))
        print("  {0} files, {1} blocks used".format(len(v.files), used))
    elif args[1] == "get" and len(args) >= 3:
        f = v.Find(args[2])
        data = v.Read(f)
        if f["kind"] == 3:
            data = TextToPlain(data)
        open(args[3] if len(args) > 3 else args[2], "wb").write(data)
    elif args[1] == "put" and len(args) >= 3:
        name = (args[3] if len(args) > 3 else args[2].split("/")[-1]).upper()
        data = open(args[2], "rb").read()
        kind = 5
        if name.endswith(".TEXT"):
            data, kind = PlainToText(data), 3
        elif name.endswith(".CODE"):
            kind = 2
        blocks = (len(data) + BLOCK - 1) // BLOCK
        v.files = [f for f in v.files if f["name"].upper() != name]                 # (Replaced if there.)
        v.files.sort(key = lambda f: f["first"])
        start, slot = 6, len(v.files)                                               # The first gap that fits.
        for i, f in enumerate(v.files):
            if f["first"] - start >= blocks:
                slot = i; break
            start = f["next"]
        if start + blocks > v.blocks or len(v.files) >= 77:
            raise ValueError("No room on {0}:".format(v.name))
        today = datetime.date.today()
        last = len(data) - (blocks - 1) * BLOCK if blocks else 0
        v.image[start * BLOCK:(start + blocks) * BLOCK] = data.ljust(blocks * BLOCK, b"\0")
        v.files.insert(slot, { "first": start, "next": start + blocks, "kind": kind, "name": name, "last": last,
                               "date": today.month | (today.day << 4) | ((today.year - 1900) % 100 << 9) })
        v.Save()
    else:
        print("ucsddisk.py <image> ls | get <name> [local] | put <local> [name]")
        return 1
    return 0

if __name__ == "__main__":
    try:
        sys.exit(Main(sys.argv[1:]))
    except (ValueError, OSError) as e:
        print("Error : {0}".format(e))
        sys.exit(1)
