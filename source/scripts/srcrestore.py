# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      srcrestore.py
#       Purpose :   Converts the reformatted TI-99/8 source (srcformat.py) back into the form
#                   TI's assemblers expect : everything but strings and comments in capitals,
#                   ; comments back to * lines and plain end of line comments.
#       Date :      18th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       srcrestore.py [-x] <source> <output>
#
#       -x : for xas99 (xdt99) : COPY of a TI catalogue name (COPY PCD2.BASLCP.SRC.EQUATE99)
#       becomes COPY "EQUATE99", the restored file of that name. (xas99fix.py does the rest.)
#
# *******************************************************************************************

import re, sys

def split_comment(line):
    """(code, comment) : the comment starts at the first ; outside a 'string' or GPL :string:."""
    i = 0
    while i < len(line):
        c = line[i]
        if c == "'" or (c == ":" and i > 0 and line[i - 1] in ", ("):
            j = i + 1
            while j < len(line):
                if line[j] == c:
                    if c == "'" and j + 1 < len(line) and line[j + 1] == "'":
                        j += 2; continue
                    break
                j += 1
            i = j + 1; continue
        if c == ";":
            return line[:i], line[i + 1:]
        i += 1
    return line, None

def upper_code(code):
    """Capitals, but not inside strings."""
    out, i = [], 0
    while i < len(code):
        c = code[i]
        if c == "'" or (c == ":" and i > 0 and code[i - 1] in ", ("):
            j = i + 1
            while j < len(code):
                if code[j] == c:
                    if c == "'" and j + 1 < len(code) and code[j + 1] == "'":
                        j += 2; continue
                    break
                j += 1
            out.append(code[i:j + 1]); i = j + 1; continue
        out.append(c.upper()); i += 1
    return "".join(out)

def restore_line(line, state=None):
    state = {} if state is None else state
    if state.get("fmt"):                                                            # GPL FMT continuation :
        state["fmt"] = line.rstrip().endswith(";")                                  # as it is.
        return line
    m = re.match(r"(\S*)(\s+)fmt(\s.*)?$", line, re.I)                            # GPL FMT : the label and
    if m and not line.startswith(";"):                                              # FMT in capitals.
        state["fmt"] = line.rstrip().endswith(";")
        return m.group(1).upper() + m.group(2) + "FMT" + (m.group(3) or "")
    if line.startswith(";"):                                                        # Full line comment.
        return "*" + line[1:]
    code, comment = split_comment(line)
    code = upper_code(code).rstrip()
    if comment is None:
        return code
    comment = comment[1:] if comment.startswith(" ") else comment
    return code + "  " + comment if code else "*" + comment

ALIASES = { "EQUATE9": "EQUATE99" }                                                 # (One file's short name.)

def xas99(line):
    """COPY PCD2.BASLCP.SRC.NAME (or "WDS1.TI98.NAME") as COPY "NAME" ($ in names is _ in
    the files)."""
    m = re.match(r'(\s+COPY\s+)"?([A-Z0-9.$_]+)"?(.*)$', line)
    if not m:
        return line
    name = m.group(2).split(".")[-1].replace("$", "_")
    return m.group(1) + '"' + ALIASES.get(name, name) + '"' + m.group(3)

def main():
    args = sys.argv[1:]
    xdt = args[0] == "-x"
    if xdt:
        args = args[1:]
    lines = open(args[0], encoding="latin-1").read().split("\n")
    if lines and lines[-1] == "":
        lines.pop()
    state = {}
    out = [restore_line(l, state) for l in lines]
    if xdt:
        out = [xas99(l) for l in out]
    open(args[1], "w", encoding="latin-1").write("\n".join(out) + "\n")

if __name__ == "__main__":
    main()
