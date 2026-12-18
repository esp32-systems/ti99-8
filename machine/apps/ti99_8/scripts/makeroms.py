#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      makeroms.py
#       Purpose :   The CPU's ROMs as C : roms.c (ROM0, ROM1 and the Pascal ROM).
#       Date :      18th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
#       makeroms.py <documents/roms directory> <roms.c>
#
#       The GROMs and the speech ROMs are made into C by the stages that use them.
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
out.close()
