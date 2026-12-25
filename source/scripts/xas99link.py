# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      xas99link.py
#       Purpose :   Links the TI-99/8 system modules as TI's task builder did (disk5/linksim.txt :
#                   task INTSIM3, groups of modules each at its own address) with xas99, which
#                   links from one base : padding modules (BSS) are put between the groups so
#                   each starts at its address. Writes one binary per group, and compares them
#                   with the ROMs if asked.
#       Date :      18th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       xas99link.py <xas99.py> <object folder> <output folder> <base:MOD,MOD...> ...
#                    [--listings <folder>] [--compare <rom folder or zip> <base=file@offset> ...]
#
#       A module given as NAME/size (size in hex) is one not on the disks : that many bytes are
#       left for it (zeros), so the modules after it are where they were. NAME/size/LABEL@offset...
#       also defines its labels the others reference (the offsets in hex, read from the ROM). Each module starts on
#       a word, as with TI's task builder (xas99 runs an odd length module on into the next).
#
#       --listings : the modules' listings (NAME.lst), to put in a reference at a module's address
#       0, which the object format cannot carry.
#
#       Writes <output folder>/group-XXXX.bin for each group (XXXX its base, hex) and link.txt
#       (the sizes, the references nothing defined : a module not on the disks, and with
#       --compare how much of each group is the same as the ROM : 2000=rom1.u25@0000 compares
#       group >2000 with rom1.u25 from offset 0, and says where they first differ).
#

import os, re, subprocess, sys, zipfile

def link(xas99, objects, output):
    """Links at 0 : (image, report)."""
    run = subprocess.run([sys.executable, xas99, "-b", "-a", "0", "-l"] + objects + ["-o", output],
                         capture_output=True, text=True)
    if not os.path.exists(output):
        sys.exit(run.stdout + run.stderr)
    return open(output, "rb").read(), run.stdout + run.stderr

def pad(xas99, folder, name, size, labels=()):
    """A module of size bytes (BSS), assembled to folder/name.obj ; labels (name, offset) are
    DEFs in it."""
    source = os.path.join(folder, name + ".a99")
    text, at = "", 0
    if labels:
        text += "       DEF  %s\n" % ",".join(n for n, o in labels)
    for label, offset in sorted(labels, key=lambda l: l[1]):
        if offset > at:
            text += "       BSS  %d\n" % (offset - at)
        text, at = text + "%-6s EQU  $\n" % label, max(at, offset)
    text += "       BSS  %d\n       END\n" % (size - at)
    open(source, "w").write(text)
    subprocess.run([sys.executable, xas99, source, "-o", os.path.join(folder, name + ".obj")], check=True,
                   capture_output=True)
    return os.path.join(folder, name + ".obj")

def definitions(placed):
    """Every DEF : name -> address, from the objects (tag 5 relocatable, 6 absolute)."""
    found = {}
    for name, module, address in placed:
        text = open(module, encoding="latin-1").read().replace("\n", "")
        for record in (text[k:k + 80] for k in range(0, len(text), 80)):               # 80 column records.
            k = 0
            while k < len(record):
                tag = record[k]
                if tag in "F: ":                                                    # The end of the record.
                    break
                length = {"0": 12, "3": 10, "4": 10, "5": 10, "6": 10}.get(tag, 4)
                if tag in "56":
                    found[record[k + 5:k + 11].strip()] = int(record[k + 1:k + 5], 16) + (address if tag == "5" else 0)
                k += 1 + length
    return found

def references_at_0(image, origin, placed, listings):
    """A reference at a module's address 0 is not linked : the object format chains references
    and 0 ends the chain (xas99 warns). The listing says which symbol it is : it is put in."""
    if not listings:
        return image, []
    image, defs, log = bytearray(image), definitions(placed), []
    for name, module, address in placed:
        listing = os.path.join(listings, name + ".lst")
        if not os.path.exists(listing):
            continue
        for line in open(listing, encoding="latin-1"):
            m = re.match(r"\d{4} 0000 0000e\s+\S*\s+DATA\s+([^,\s]+)", line)
            if m:
                symbol = m.group(1)
                if symbol not in defs:
                    sys.exit("%s : %s at >0000 is not defined" % (name, symbol))
                image[address - origin:address - origin + 2] = defs[symbol].to_bytes(2, "big")
                log.append("%s : the reference at >%04X put in by hand (%s, >%04X)" % (name, address, symbol, defs[symbol]))
                break
    return bytes(image), log

def main():
    xas99, objects, output = sys.argv[1], sys.argv[2], sys.argv[3]
    args, compare = sys.argv[4:], []
    listings = None
    if "--listings" in args:
        k = args.index("--listings")
        listings = args[k + 1]
        args = args[:k] + args[k + 2:]
    if "--compare" in args:
        k = args.index("--compare")
        args, compare = args[:k], args[k + 1:]
    groups = []
    for spec in args:
        base, names = spec.split(":")
        groups.append((int(base, 16), names.split(",")))
    os.makedirs(output, exist_ok=True)
    scratch = os.path.join(output, "scratch")
    order, address, sizes, gaps, placed, holes = [], groups[0][0], [], [], [], []
    for k, (base, names) in enumerate(groups):                                      # The groups, padded.
        if base < address:
            sys.exit("group at >%04X overlaps the one before (ends >%04X)" % (base, address))
        if base > address:
            order.append(pad(xas99, output, "pad%d" % k, base - address))
        address = base
        for n, name in enumerate(names):
            if "/" in name:                                                         # Not on the disks : a gap.
                name, size, *labels = name.split("/")
                size = int(size, 16)
                labels = [(l.split("@")[0], int(l.split("@")[1], 16)) for l in labels]
                order.append(pad(xas99, output, "gap-" + name, size, labels))
                holes.append((address, address + size))
                gaps.append("%s : >%04X-%04X, >%X bytes, not on the disks%s" % (name, address, address + size - 1, size,
                            "".join(" ; %s >%04X" % (l, address + o) for l, o in labels)))
            else:
                module = os.path.join(objects, name + ".obj")
                size = len(link(xas99, [module], scratch)[0])
                order.append(module)
                placed.append((name, module, address))
                if size % 2 and n < len(names) - 1:                                 # TI's task builder starts
                    order.append(pad(xas99, output, "even-" + name, 1))            # each module on a word.
                    size += 1
            address += size
        sizes.append(address - base)
    image, report = link(xas99, order, scratch)
    os.remove(scratch)
    image, patched = references_at_0(image, groups[0][0], placed, listings)
    log = []
    for k, (base, modules) in enumerate(groups):
        part = image[base - groups[0][0]:base - groups[0][0] + sizes[k]]
        name = os.path.join(output, "group-%04X.bin" % base)
        open(name, "wb").write(part)
        log.append("group >%04X : %d bytes, to >%04X (%s)" % (base, len(part), base + len(part) - 1,
                   " ".join(m.split("/")[0] for m in modules)))
    log += gaps
    log += patched
    missing = sorted(set(re.findall(r"Unknown reference: (\S+), substituting", report)))
    log.append("references not defined : " + (" ".join(missing) if missing else "none"))
    if compare:
        folder = compare[0]                                                         # A folder, or a zip.
        read = (lambda n: open(os.path.join(folder, n), "rb").read()) if os.path.isdir(folder) else zipfile.ZipFile(folder).read
        for spec in compare[1:]:
            base, where = spec.split("=")
            name, offset = where.split("@")
            rom = read(name)[int(offset, 16):]
            part = open(os.path.join(output, "group-%s.bin" % base.upper()), "rb").read()
            n = min(len(part), len(rom))
            start = int(base, 16)
            inside = [i for i in range(n) if any(a <= start + i < b for a, b in holes)]
            n, inside = n - len(inside), set(inside)
            differ = [i for i in range(min(len(part), len(rom))) if part[i] != rom[i] and i not in inside]
            first = ", first differs at >%04X" % (start + differ[0]) if differ else ""
            log.append("group >%s against %s at >%s : %d of %d bytes the same (%.1f%%)%s%s" %
                       (base.upper(), name, offset, n - len(differ), n, 100.0 * (n - len(differ)) / n, first,
                        " (not counting %d bytes of modules not on the disks)" % len(inside) if inside else ""))
    open(os.path.join(output, "link.txt"), "w").write("\n".join(log) + "\n")
    print("\n".join(log))

if __name__ == "__main__":
    main()
