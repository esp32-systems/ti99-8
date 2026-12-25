# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      srcformat.py
#       Purpose :   Reformats the TI-99/8 system source (documents/reference/rom-source, as extracted from
#                   the 998Source disks) : PascalCase identifiers and comments, lower case mnemonics,
#                   registers and keywords, comments after semicolons, end of line comments
#                   aligned, the programmers' initials and dates (columns 73-80) removed.
#                   srcrestore.py converts the result back into a form that assembles.
#       Date :      18th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       srcformat.py <original.txt> <kind> <output>     One file : kind is asm (TMS9995
#                                                       assembler), gpl (GPL) or text (notes,
#                                                       job control : only the initials go).
#       srcformat.py --tree <original.zip> <directory>  The whole source, from the archive of
#                                                       the original : folder/name.asm / .gpl / .txt
#       srcformat.py --check <original.zip> <directory> Checks the directory is the archive
#                                                       reformatted, and that srcrestore.py gives
#                                                       back the original (bar spacing, initials).
#
# *******************************************************************************************

import io, os, re, sys, zipfile

COMMENT_COLUMN = 40                                                                 # End of line comments start here.
MNEMONIC_COLUMN = 8
OPERAND_WIDTH = 7                                                                   # Mnemonic field width.

NO_OPERANDS = set("""IDLE RSET RTWP CKON CKOF LREX NOP RT PAGE EVEN UNL LIST UNLM LISTM RTN RTNC RTGR
                     FEND EXIT $ELSE $REPEAT SCAN CONT EXEC RTNB OVF CARRY GT H HOME""".split())
                                                                                    # (END may have one.)
KEYWORDS = set("""THEN GOTO IF ELSE AND OR NOT XOR RAM VDP BIT TO WHILE UNTIL OF DO CASE FROM""".split())
AREAS = set("""RAM ROM GROM VDP VRAM""".split())                                    # GPL RAM( ROM( ...

def initials(line):
    """The line without the programmers' initials / dates / change bars in columns 73-80."""
    line = line.rstrip()
    while True:                                                                     # From the right : a field
        gap = line.rfind("  ")                                                      # after two spaces, from
        start = gap + 2 if gap >= 0 else 0                                          # column 67 on.
        while start < len(line) and line[start] == " ":
            start += 1
        field = line[start:]
        if gap < 0 or start < 66 or not re.fullmatch(r"(?:[A-Z]{1,4}|\||AAAAATA|ATAATA)(?:\s?[0-9/]{4,8})?|(?:[A-Z]{1,4}|\|) [A-Z]{1,4}", field):
            return line
        line = line[:start].rstrip()

def pascal(word):
    """An identifier in PascalCase : each run of letters capitalised, $ and _ kept."""
    return re.sub(r"[A-Za-z]+", lambda m: m.group(0)[0].upper() + m.group(0)[1:].lower(), word)

def pascal_text(text):
    """Comment text in PascalCase : each word capitalised (not hex after >, nor letters
    joined to a number, as in 10ms ; don't stays don't)."""
    return re.sub(r"(?<![>\w'])[A-Za-z][A-Za-z']*", lambda m: m.group(0)[0].upper() + m.group(0)[1:].lower(), text)

def split_operand(text, macro):
    """(operand, comment) : the operand ends at the first space outside a string ; for the
    GPL structured macros ($IF ...) at the first run of two or more spaces."""
    i = 0
    while i < len(text):
        c = text[i]
        if c == "'":                                                                # 'string' ('' inside)
            j = i + 1
            while j < len(text):
                if text[j] == "'":
                    if j + 1 < len(text) and text[j + 1] == "'":
                        j += 2; continue
                    break
                j += 1
            i = j + 1; continue
        if c == ":" and (i == 0 or text[i - 1] in ", ("):                           # GPL :string:
            j = text.find(":", i + 1)
            i = (j if j >= 0 else len(text)) + 1; continue
        if c == " ":
            if not macro or text[i:i + 2] == "  " or i + 1 >= len(text):
                break
        i += 1
    return text[:i], text[i:].strip()

def tokens(text):
    """Whitespace separated tokens, strings kept whole : [(start, end)]."""
    out, i = [], 0
    while i < len(text):
        if text[i] == " ":
            i += 1; continue
        j = i
        while j < len(text) and text[j] != " ":
            if text[j] == "'" or (text[j] == ":" and (j == i or text[j - 1] in ",(+-*/")):
                k = text.find(text[j], j + 1)
                j = len(text) if k < 0 else k + 1
            else:
                j += 1
        out.append((i, j)); i = j
    return out

def split_macro(mnemonic, text):
    """(operand, comment) for the GPL structured macros : $IF cond THEN / GOTO label,
    $WHILE cond [DO], $UNTIL cond, $END / $SEND [IF / WHILE / CASE], $SELSE [IF]."""
    t = tokens(text)
    words = [text[a:b] for a, b in t]
    n = 0
    if mnemonic in ("$IF", "$WHILE", "$UNTIL"):
        if mnemonic == "$IF":
            for k, w in enumerate(words):
                if w == "THEN":
                    n = k + 1; break
                if w == "GOTO":
                    n = min(k + 2, len(words)); break
        if n == 0:                                                                  # [.BITn] a [.NOT.]
            k = 0                                                                   # [.op. b] [DO], or a
            if k < len(words) and re.fullmatch(r"\.[A-Z]+\.", words[k]):             # flag : .CARRY.
                k += 1
            else:
                if k < len(words) and words[k].startswith(".BIT"):
                    k += 1
                k += 1
                if k < len(words) and words[k] == ".NOT.":
                    k += 1
                if k < len(words) and re.fullmatch(r"\.[A-Z]+\.", words[k]):
                    k += 2
            if k < len(words) and words[k] == "DO":
                k += 1
            n = min(k, len(words))
    elif mnemonic in ("$END", "$SEND", "$SELSE"):
        n = 1 if words and words[0] in ("IF", "WHILE", "CASE") else 0
    if n == 0:
        return "", text.strip()
    operand = " ".join(text[a:b] for a, b in t[:n])
    return operand, text[t[n - 1][1]:].strip() if n < len(t) else ""

def case_operand(text, macro):
    """Identifiers PascalCase ; registers, keywords and GPL prefixes lower case ; strings,
    numbers and hex unchanged."""
    out, i = [], 0
    while i < len(text):
        c = text[i]
        if c == "'" or (c == ":" and (i == 0 or text[i - 1] in ", (+-*/")):       # Strings as they are.
            close = c
            j = i + 1
            while j < len(text):
                if text[j] == close:
                    if close == "'" and j + 1 < len(text) and text[j + 1] == "'":
                        j += 2; continue
                    break
                j += 1
            out.append(text[i:j + 1]); i = j + 1; continue
        if c == ">":                                                                # Hex as it is.
            m = re.match(r">[0-9A-Fa-f]*", text[i:])
            out.append(m.group(0)); i += len(m.group(0)); continue
        m = re.match(r"[A-Za-z$_][A-Za-z0-9$_]*", text[i:])
        if m and not (i > 0 and text[i - 1].isdigit()):
            w = m.group(0); after = text[i + len(w):i + len(w) + 1]; before = text[i - 1:i] if i else ""
            if re.fullmatch(r"R(1[0-5]|[0-9])", w):
                w = w.lower()
            elif len(w) == 1 and after in ("@", "*"):                               # GPL V@ G@ V*
                w = w.lower()
            elif before == "." and after in (".", "("):                             # .EQ. .BIT(
                w = w.lower()
            elif (w in AREAS and after == "(") or (macro and w in KEYWORDS):
                w = w.lower()
            elif w != "$":
                w = pascal(w)
            out.append(w); i += len(m.group(0)); continue
        out.append(c); i += 1
    return "".join(out)

def comment_out(code, comment):
    """The code with its end of line comment, aligned (a ; already there is dropped)."""
    comment = comment[1:].strip() if comment.startswith(";") else comment
    comment = pascal_text(comment)
    if not comment:
        return code.rstrip()
    code = code.rstrip()
    pad = COMMENT_COLUMN - len(code) if len(code) < COMMENT_COLUMN - 1 else 2
    return code + " " * pad + "; " + comment

def format_line(line, kind, state=None):
    state = {} if state is None else state
    line = initials(line.expandtabs())
    if kind == "text" or not line.strip():
        return line
    if kind == "gpl" and line[0] not in "*?":                                       # GPL FMT blocks : as they
        t = line.split()                                                            # are (; continues them),
        fields = t if line[0] == " " else t[1:]                                     # but the label and FMT.
        if state.get("fmt") or (fields and fields[0] == "FMT"):
            state["fmt"] = line.rstrip().endswith(";")
            if fields and fields[0] == "FMT":
                m = re.match(r"(\S*)(\s+)FMT(.*)$", line)
                return pascal(m.group(1)) + m.group(2) + "fmt" + m.group(3)
            return line
    if line[0] == "*":                                                              # Full line comment.
        return (";" + pascal_text(line[1:])).rstrip()
    if line[0] == "?":                                                              # ?COPY, ?DIRECTORY
        word, _, rest = line.partition(" ")
        return (word.lower() + " " + rest.strip()).rstrip()
    label = ""
    if line[0] != " ":
        label, _, line = line.partition(" ")
        line = " " + line
    m = re.match(r"(\s*)(\S+)(.*)$", line)
    if not m:                                                                       # A label alone.
        return pascal(label)
    indent, mnemonic, rest = len(m.group(1)), m.group(2), m.group(3)
    upper = mnemonic.upper()
    macro = upper.startswith("$")
    rest = rest.strip() if not macro else rest.lstrip()
    if macro:
        operand, comment = split_macro(upper, rest)
    elif kind == "gpl" and upper == "MOVE" and re.match(r"\S+\s+FROM\s+\S+\s+TO\s+\S+", rest):
        m = re.match(r"(\S+)\s+FROM\s+(\S+)\s+TO\s+(\S+)(.*)$", rest)
        operand, comment = "%s FROM %s TO %s" % m.group(1, 2, 3), m.group(4).strip()
        macro = True                                                                # (FROM, TO : keywords)
    elif upper in NO_OPERANDS or (upper == "END" and not re.match(r"[A-Z][A-Z0-9$_]*(\s|$)", rest)) or \
         (upper == "RAND" and kind == "gpl" and not re.match(r"[>0-9:@#*]", rest)):     # (RAND n, or RAND.)
        operand, comment = "", rest.strip()
    else:
        operand, comment = split_operand(rest, macro)
    depth = state.get("depth", 0)                                                  # GPL : indented by the
    if upper in ("$END", "$SEND", "$UNTIL"):                                       # $IF / $WHILE / $REPEAT
        depth = max(0, depth - 1)                                                   # nesting.
    shown = depth - 1 if upper in ("$ELSE", "$SELSE") and depth else depth
    if (upper == "$IF" and operand.upper().endswith("THEN")) or upper in ("$WHILE", "$REPEAT"):
        state["depth"] = depth + 1
    else:
        state["depth"] = depth
    column = MNEMONIC_COLUMN + 2 * shown
    code = pascal(label)
    code += " " * max(1, column - len(code))
    if operand:
        code += mnemonic.lower().ljust(OPERAND_WIDTH - 1) + " " + case_operand(operand, macro)
    else:
        code += mnemonic.lower()
    return comment_out(code, comment)

TEXT = set("""ASSMALL BUG BURNIN CONTROL PLANS LINKSIM LINKSIM_ GROMMAP""".split())   # Not source.
GPL = set("""TAPEDSR TESTIO TGBASG EDIT EDIT_ EQUATEG MONITOR PSCAN GROMDSR GSUB GSUB2 MACHINE
             MEMORY FMEX GDSR GROMBAS E_EDIT E_FMEX E_GSUB2 E_MONIT E_MSG E_MSGERR E_PSCAN
             E_SUBS E_TAPE""".split())

def kind_of(name):
    """asm, gpl or text, from the TI file name (as extracted : $ is _)."""
    return "text" if name in TEXT else "gpl" if name in GPL else "asm"

def format_text(text, kind):
    lines = text.split("\n")
    while lines and not lines[-1].strip():
        lines.pop()
    state = {}
    return "\n".join(format_line(l, kind, state) for l in lines) + "\n"

#
#       Where each file goes : a folder for each ROM's source (in the order it is built, which
#       documents/reference/rom-source/Makefile gives), the files they include, the source of no ROM here,
#       and the notes. (GROMDSR and GROMMAP are on two disks, the same : one file each.)
#
FOLDERS = {
    "rom0":    "INTSIM XOPS BIPHAS FLTPT CSN SCREEN XMLTB1",
    "rom1":    """BLWPTAB X3SUBS TRINSIC CNSXB STRING PSCAN99 X2SUBS FLMGRSUP PARSE BASSUP FORNEXT
                  GSUBSUP ASSMSUP FILES XMLTB2""",
    "grom0":   "MONITOR TAPEDSR GSUB",
    "grom1":   "EDIT PSCAN GSUB2",
    "grom2":   "FMEX",
    "include": """EQUATE99 FPEQ EQUATEG E_EDIT E_FMEX E_GSUB2 E_MONIT E_MSG E_MSGERR E_PSCAN E_SUBS
                  E_TAPE""",
    "notes":   "ASSMALL BUG BURNIN CONTROL PLANS LINKSIM LINKSIM_ GROMMAP",
}
FOLDER = {name: folder for folder, names in FOLDERS.items() for name in names.split()}

def folder_of(name):
    """The folder of a file (its TI name) : other/ if it is in no ROM here."""
    return FOLDER.get(name, "other")

#
#       Corrections made to the reformatted source, where TI's own would not assemble as it
#       stands : (old, new) replaced in the file. TI's assembler cut names to 6 characters,
#       so FMEX's C$WRITE was C$WRIT (I/O code 3) to it ; names here are not cut.
#
CORRECTIONS = {
    "grom2/fmex.gpl": [("C$Write", "C$Writ")],
}

def corrected(path, text):
    """The reformatted text with its CORRECTIONS made."""
    for old, new in CORRECTIONS.get(path, []):
        if old not in text:
            raise ValueError("%s : no %s to correct" % (path, old))
        text = re.sub(r"(?<![\w$])" + re.escape(old) + r"(?![\w$])", new, text)
    return text

def tree(archive):
    """{ folder/name.ext : (original text, formatted text) } from the archive."""
    out = {}
    with zipfile.ZipFile(archive) as z:
        for entry in sorted(z.namelist()):
            if not entry.endswith(".txt"):
                continue
            folder, name = os.path.split(entry)
            name = name[:-4]
            kind = kind_of(name)
            text = z.read(entry).decode("latin-1")
            extension = {"asm": ".asm", "gpl": ".gpl", "text": ".txt"}[kind]
            out[os.path.join(folder_of(name), name.lower() + extension)] = (text, format_text(text, kind))
    return out

def check(archive, directory):
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import srcrestore
    errors = 0
    for path, (original, formatted) in tree(archive).items():
        here = open(os.path.join(directory, path), encoding="latin-1").read()
        if here != corrected(path, formatted):
            print("not the archive reformatted : " + path); errors += 1
        if path.endswith(".txt"):
            continue
        state = {}
        back = [srcrestore.restore_line(l, state) for l in formatted.rstrip("\n").split("\n")]
        first = [initials(l.expandtabs()) for l in original.rstrip("\n").split("\n")]
        first = [a if a.startswith("*") else re.sub(r"\s;", " ", a) for a in first]  # (; comments : the ; goes.)
        first = first[:len(back)]
        for a, b in zip(first, back):
            if " ".join(a.upper().split()) != " ".join(b.upper().split()):   # (Comments : any case.)
                print("%s : %s <> %s" % (path, a, b)); errors += 1
    print("%d files, %d errors" % (len(tree(archive)), errors))
    return errors

def main():
    if sys.argv[1] == "--tree":
        for path, (original, formatted) in tree(sys.argv[2]).items():
            target = os.path.join(sys.argv[3], path)
            os.makedirs(os.path.dirname(target), exist_ok=True)
            open(target, "w", encoding="latin-1").write(corrected(path, formatted))
    elif sys.argv[1] == "--check":
        sys.exit(1 if check(sys.argv[2], sys.argv[3]) else 0)
    else:
        source, kind, target = sys.argv[1], sys.argv[2], sys.argv[3]
        open(target, "w", encoding="latin-1").write(format_text(open(source, encoding="latin-1").read(), kind))

if __name__ == "__main__":
    main()
