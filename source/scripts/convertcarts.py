#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      convertcarts.py
#       Purpose :   Make .ti8 cartridge files (documents/components/cartridge.md) from TOSEC style zips.
#       Date :      18th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
#       convertcarts.py <directory of zips, or zip files> <output directory> [-v]
#
#       Each cartridge is the zips sharing its name less "(Part n of m)" / "(File n of m)".
#       Its .ti8 is that name : "Alpiner (1982)(Texas Instruments)[PHM 3056].ti8".
#
# *******************************************************************************************
# *******************************************************************************************

import os, re, sys, zipfile

GROM_SLOT = 8192
ROM_BANK = 8192

def parts_name(name):
    """The cartridge's name : the zip's, without .zip and its part number."""
    name = re.sub(r"\.zip$", "", name, flags=re.I)
    return re.sub(r"\s*\((Part|File) \d+ of \d+\)", "", name).strip()

def grom_blocks(data):
    """A GROM image from GROM 3 : the GROMs in it, as (number, bytes) : 6K if a real GROM."""
    blocks = []
    for n in range(5):
        slot = data[n * GROM_SLOT:(n + 1) * GROM_SLOT]
        if len(slot) == 0:
            break
        if len(slot) <= 6144:
            slot = slot + bytes(6144 - len(slot))
        else:
            slot = slot + bytes(GROM_SLOT - len(slot))
            tail = slot[6144:]
            ored = bytes(a | b for a, b in zip(slot[4096:6144], slot[2048:4096]))
            if tail == ored or tail == bytes(2048) or tail == b"\xff" * 2048:
                slot = slot[:6144]                                                  # A real GROM's 6K.
        if any(slot):
            blocks.append((3 + n, slot))
    return blocks

def is_grom(data):
    """Is an 8K file a real GROM ? The last 2K of one read as the OR of the two before (some files are all named .bin)."""
    ored = bytes(a | b for a, b in zip(data[4096:6144], data[2048:4096]))
    return len(data) == GROM_SLOT and data[0] == 0xAA and data[6144:] == ored

def convert(name, members, out_dir, verbose):
    """members : (file name, bytes) of one cartridge. Writes the .ti8 ; returns its title."""
    grom, banks, bins = None, {}, []
    for file, data in members:
        ext = file.rsplit(".", 1)[-1].lower()
        if ext == "g" and grom is not None and len(data) == ROM_BANK and not is_grom(data):
            banks[0] = data                                                         # A second part that is its ROM (Demon Attack).
        elif ext == "g":
            grom = data
        elif ext == "c":
            banks[0] = data
        elif ext == "d":
            banks[1] = data
        elif ext == "bin":
            bins.append((file, data))
    for file, data in sorted(bins):                                                 # .bin : by size, in file order.
        if (len(data) > ROM_BANK or is_grom(data)) and grom is None:
            grom = data
        elif 0 not in banks:
            banks[0] = data
        else:
            banks[max(banks) + 1] = data
    blocks = []
    if grom is not None:
        blocks += [(ord("G"), n, d) for n, d in grom_blocks(grom)]
    if banks:
        count = 1
        while count < len(banks):
            count *= 2
        rom = b""
        for i in range(count):
            bank = banks.get(i, banks[0])[:ROM_BANK]
            rom += bank + b"\xff" * (ROM_BANK - len(bank))
        blocks.append((ord("C"), 0, rom))
    if not blocks:
        return None
    title = re.sub(r"\s*[\(\[].*$", "", name)                                        # The name, less (...) [...].
    flags = 1 if re.search(r"mini memory", name, re.I) else 0
    header = bytearray(256)
    header[0:4] = b"TI8C"
    header[4], header[5], header[6] = 1, len(blocks), flags
    header[8:8 + len(title[:32])] = title[:32].encode("ascii", "replace")
    for i, (t, n, d) in enumerate(blocks):
        e = 128 + 4 * i
        header[e], header[e + 1] = t, n
        header[e + 2], header[e + 3] = (len(d) // 256) >> 8, (len(d) // 256) & 0xFF
    with open(os.path.join(out_dir, name + ".ti8"), "wb") as f:
        f.write(bytes(header) + b"".join(d for t, n, d in blocks))
    if verbose:
        print("{0:60.60} {1:24.24} {2}".format(name, title,
              " ".join("{0}{1}:{2}K".format(chr(t), n, len(d) // 1024) for t, n, d in blocks)))
    return title

def main():
    args = [a for a in sys.argv[1:] if a != "-v"]
    verbose = "-v" in sys.argv
    source, out_dir = args[0], args[1]
    zips = [os.path.join(source, z) for z in sorted(os.listdir(source))] if os.path.isdir(source) else args[:-1]
    out_dir = args[-1]
    os.makedirs(out_dir, exist_ok=True)
    carts = {}
    for z in zips:
        if z.lower().endswith(".zip"):
            carts.setdefault(parts_name(os.path.basename(z)), []).append(z)
    made = 0
    for name, files in sorted(carts.items()):
        members = []
        for z in files:
            with zipfile.ZipFile(z) as zf:
                for info in zf.infolist():
                    if not info.is_dir():
                        members.append((info.filename, zf.read(info)))
        if convert(name, members, out_dir, verbose) is not None:
            made += 1
        else:
            print("Nothing in " + name, file=sys.stderr)
    print("{0} cartridges made in {1}".format(made, out_dir))

if __name__ == "__main__":
    main()
