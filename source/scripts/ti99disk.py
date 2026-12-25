# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      ti99disk.py
#       Purpose :   Lists and extracts the files on a TI-99 disk image : a sector dump (.dsk,
#                   256 bytes a sector) or a PC99 style track dump (the FM / MFM bytes with
#                   their address marks, as the WHTech 99/8 source disks are).
#       Date :      18th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       ti99disk.py <image> [<output directory>]
#
#       Lists the files ; with a directory, writes each into it : DIS/VAR and DIS/FIX files as
#       text (a line a record), the others as their raw records (.bin), with a TIFILES header
#       left off.
#
# *******************************************************************************************

import os, re, sys

def sectors_from_track_dump(data):
    """Sectors by (track, side, sector) from a track dump : ID marks A1A1A1FE, data A1A1A1FB."""
    found = {}
    for m in re.finditer(rb"\xa1\xa1\xa1\xfe", data):
        p = m.start() + 4
        track, side, sector, size = data[p], data[p + 1], data[p + 2], data[p + 3]
        d = data.find(b"\xa1\xa1\xa1\xfb", p, p + 80)
        if d < 0:
            continue
        found[(track, side, sector)] = data[d + 4:d + 4 + (128 << size)]
    return found

def logical_sectors(data):
    """The disk as a list of 256 byte logical sectors."""
    if len(data) % 256 == 0 and data[13:16] == b"DSK":
        return [data[i:i + 256] for i in range(0, len(data), 256)]
    found = sectors_from_track_dump(data)
    tracks = 1 + max(t for t, s, n in found)
    per_track = 1 + max(n for t, s, n in found)
    sides = 1 + max(s for t, s, n in found)
    out = []
    for side in range(sides):                                                       # Side 1's tracks run backwards.
        for i in range(tracks):
            track = i if side == 0 else tracks - 1 - i
            for n in range(per_track):
                out.append(found.get((track, side, n), bytes(256)))
    return out

def files(sectors):
    """The files : (name, type, record length, records, content sectors)."""
    index = sectors[1]
    result = []
    for i in range(0, 256, 2):
        fdr_number = (index[i] << 8) | index[i + 1]
        if fdr_number == 0:
            break
        fdr = sectors[fdr_number]
        name = fdr[0:10].decode("latin-1").rstrip()
        flags, per_sector = fdr[12], fdr[13]
        allocated = (fdr[14] << 8) | fdr[15]
        eof_offset, record_length = fdr[16], fdr[17]
        level3 = fdr[18] | (fdr[19] << 8)
        chain = []
        for p in range(28, 256, 3):                                                 # Blocks : start sector, last offset.
            a, b, c = fdr[p], fdr[p + 1], fdr[p + 2]
            start = a | ((b & 0x0F) << 8)
            last = (b >> 4) | (c << 4)
            if start == 0 and last == 0:
                break
            chain.append((start, last))
        content, previous = [], -1
        for start, last in chain:
            for k in range(last - previous):
                content.append(sectors[start + k])
            previous = last
        result.append((name, flags, per_sector, eof_offset, record_length, level3, content[:allocated]))
    return result

def describe(flags, record_length):
    if flags & 1:
        return "PROGRAM"
    kind = "INT" if flags & 2 else "DIS"
    return "{0}/{1} {2}".format(kind, "VAR" if flags & 0x80 else "FIX", record_length)

def records(flags, per_sector, eof_offset, record_length, level3, content):
    """The records of a data file."""
    out = []
    if flags & 0x80:                                                                # Variable : length byte, $FF ends.
        for i, s in enumerate(content):
            p = 0
            while p < 256 and s[p] != 0xFF:
                n = s[p]
                out.append(s[p + 1:p + 1 + n])
                p += 1 + n
    else:
        for s in content:
            for k in range(per_sector):
                out.append(s[k * record_length:(k + 1) * record_length])
        out = out[:level3]
    return out

def main():
    data = open(sys.argv[1], "rb").read()
    sectors = logical_sectors(data)
    print("Volume {0}".format(sectors[0][0:10].decode("latin-1").rstrip()))
    folder = sys.argv[2] if len(sys.argv) > 2 else None
    if folder:
        os.makedirs(folder, exist_ok=True)
    for name, flags, per_sector, eof_offset, record_length, level3, content in files(sectors):
        print("  {0:10} {1:12} {2:4} sectors".format(name, describe(flags, record_length), len(content)))
        if not folder:
            continue
        safe = re.sub(r"[^A-Za-z0-9_.-]", "_", name)
        if flags & 1:                                                               # Program : the bytes.
            size = (len(content) - 1) * 256 + (eof_offset or 256) if content else 0
            open(os.path.join(folder, safe + ".bin"), "wb").write(b"".join(content)[:size])
        elif not flags & 2:                                                         # Display : text.
            lines = [r.decode("latin-1").rstrip() for r in records(flags, per_sector, eof_offset, record_length, level3, content)]
            open(os.path.join(folder, safe + ".txt"), "w").write("\n".join(lines) + "\n")
        else:
            open(os.path.join(folder, safe + ".bin"), "wb").write(
                b"".join(records(flags, per_sector, eof_offset, record_length, level3, content)))

if __name__ == "__main__":
    main()
