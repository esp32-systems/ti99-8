#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      makeroms.py
#       Purpose :   The ROMs as C : roms.c (ROM0, ROM1, the Pascal ROM and the GROMs).
#       Date :      18th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
#       makeroms.py <documents/roms directory> <roms.c>
#
#       A GROM library is its GROMs' 6K one after another (GROM n at 6K x n). The speech
#       ROMs (cd2325a.vsm, cd2326a.vsm) are one 32K array, as dumped : each byte as the
#       synthesizer reads it serially, its first bit in bit 0.
#
# *******************************************************************************************
# *******************************************************************************************

import os, sys

ROMS = [    # (file, C name, size, what)
    ("rom0.u4",     "rom0",     8192,   "ROM0 : logical $0000-$1FFF, 4A mode"),
    ("rom1.u25",    "rom1",     32768,  "ROM1 : physical $FFA000-$FFDFFF ($0000-$3FFF), the DSR windows ($4000-$7FFF)"),
    ("pascal.u25a", "pascalROM",16384,  "The Pascal ROM : physical $F00000-$F03FFF"),
]

directory, target = sys.argv[1], sys.argv[2]
out = open(target, "w")
out.write("//\n//      Made by scripts/makeroms.py from documents/roms : do not edit.\n//\n\n")
out.write("#include <stdint.h>\n")
for name, cname, size, what in ROMS:
    data = open(os.path.join(directory, name), "rb").read()
    assert len(data) == size, name + " is not " + str(size) + " bytes"
    out.write("\n//\n//      {0} ({1})\n//\n".format(what, name))
    out.write("const uint8_t {0}[{1}] = {{\n".format(cname, size))
    for i in range(0, size, 16):
        out.write("    " + ",".join("0x%02X" % b for b in data[i:i + 16]) + ",\n")
    out.write("};\n")

GROMS = [   # (library, C name, count, what)
    ("f830", "gromSystem", 3, "The system GROMs : $9800 / $F830"),
    ("f840", "gromP0",    8, "The p-System GROM library 0 : $F840 (MAME calls it text to speech)"),
    ("f850", "gromP8",     8, "The Pascal (P8) GROMs : $F850"),
    ("f860", "gromP3",     3, "The Pascal (P3) GROMs : $F860"),
]
for lib, cname, count, what in GROMS:
    data = b""
    for n in range(count):
        part = open(os.path.join(directory, "g%d_%s.bin" % (n, lib)), "rb").read()
        assert len(part) == 6144, "g%d_%s.bin is not 6K" % (n, lib)
        data += part
    out.write("\n//\n//      {0} (g0-g{1}_{2}.bin)\n//\n".format(what, count - 1, lib))
    out.write("const uint8_t {0}[{1}] = {{\n".format(cname, len(data)))
    for i in range(0, len(data), 16):
        out.write("    " + ",".join("0x%02X" % b for b in data[i:i + 16]) + ",\n")
    out.write("};\n")

data = b"".join(open(os.path.join(directory, n), "rb").read() for n in ("cd2325a.vsm", "cd2326a.vsm"))
assert len(data) == 32768, "the speech ROMs are not 2 x 16K"
out.write("\n//\n//      The speech ROMs : the synthesizer's 32K (cd2325a.vsm, cd2326a.vsm)\n//\n")
out.write("const uint8_t speechROM[32768] = {\n")
for i in range(0, len(data), 16):
    out.write("    " + ",".join("0x%02X" % b for b in data[i:i + 16]) + ",\n")
out.write("};\n")
out.close()
