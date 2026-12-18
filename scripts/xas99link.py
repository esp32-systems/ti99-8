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
#                    [--compare <rom zip> <base=file@offset> ...]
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

def pad(xas99, folder, name, size):
    """A module of size bytes (BSS), assembled to folder/name.obj."""
    source = os.path.join(folder, name + ".a99")
    open(source, "w").write("       BSS  %d\n       END\n" % size)
    subprocess.run([sys.executable, xas99, source, "-o", os.path.join(folder, name + ".obj")], check=True,
                   capture_output=True)
    return os.path.join(folder, name + ".obj")

def main():
    xas99, objects, output = sys.argv[1], sys.argv[2], sys.argv[3]
    args, compare = sys.argv[4:], []
    if "--compare" in args:
        k = args.index("--compare")
        args, compare = args[:k], args[k + 1:]
    groups = []
    for spec in args:
        base, names = spec.split(":")
        groups.append((int(base, 16), [os.path.join(objects, n + ".obj") for n in names.split(",")]))
    os.makedirs(output, exist_ok=True)
    scratch = os.path.join(output, "scratch")
    sizes = []
    for base, modules in groups:                                                    # Each group's size.
        image, _ = link(xas99, modules, scratch)
        sizes.append(len(image))
    order, address = [], groups[0][0]
    for k, (base, modules) in enumerate(groups):                                    # The groups, padded.
        if base < address:
            sys.exit("group at >%04X overlaps the one before (ends >%04X)" % (base, address))
        if base > address:
            order.append(pad(xas99, output, "pad%d" % k, base - address))
        order += modules
        address = base + sizes[k]
    image, report = link(xas99, order, scratch)
    os.remove(scratch)
    log = []
    for k, (base, modules) in enumerate(groups):
        part = image[base - groups[0][0]:base - groups[0][0] + sizes[k]]
        name = os.path.join(output, "group-%04X.bin" % base)
        open(name, "wb").write(part)
        log.append("group >%04X : %d bytes, to >%04X (%s)" % (base, len(part), base + len(part) - 1,
                   " ".join(os.path.basename(m)[:-4] for m in modules)))
    missing = sorted(set(re.findall(r"Unknown reference: (\S+), substituting", report)))
    log.append("references not defined : " + (" ".join(missing) if missing else "none"))
    if compare:
        roms = zipfile.ZipFile(compare[0])
        for spec in compare[1:]:
            base, where = spec.split("=")
            name, offset = where.split("@")
            rom = roms.read(name)[int(offset, 16):]
            part = open(os.path.join(output, "group-%s.bin" % base.upper()), "rb").read()
            n = min(len(part), len(rom))
            differ = [i for i in range(n) if part[i] != rom[i]]
            first = ", first differs at >%04X" % (int(base, 16) + differ[0]) if differ else ""
            log.append("group >%s against %s at >%s : %d of %d bytes the same (%.1f%%)%s" %
                       (base.upper(), name, offset, n - len(differ), n, 100.0 * (n - len(differ)) / n, first))
    open(os.path.join(output, "link.txt"), "w").write("\n".join(log) + "\n")
    print("\n".join(log))

if __name__ == "__main__":
    main()
