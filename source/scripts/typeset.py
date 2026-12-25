# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      typeset.py
#       Purpose :   Typeset a manual, from its proofread text, as a PDF
#       Date :      16th December 2026 (from the Camputers Lynx emulator ; A4 and figures 18th December 2026)
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 typeset.py <source.txt> <output.pdf>
#
#       The source is plain text, in a few simple conventions :
#
#           % title : <text>        The title (and % subtitle, % author, % note : lines)
#           # Heading               A chapter : a new page, in the contents
#           ## Heading              A section, in the contents
#           ### Heading             A sub-section
#           (text)                  A paragraph : lines up to a blank line are joined
#           ```                     A listing (in a fixed width face), lines kept, to ```
#           | a | b |               A table : the first row is its heading. |- rows are rules
#           - item                  A list item (a line starting with two spaces continues it)
#           > text                  A note, indented
#           ~~~                     A page break
#           ![caption](file.png)    A figure, scaled to the page width (the path relative to the source) ;
#                                   one whose PNG gives its resolution (dpi) at its own size, if it fits
#
#       Header lines also : % page : A4 (A5 is the default), % chapters : continuous (no new page for
#       a chapter), % publisher : <text>.
#
#       In text : **bold**, *italic*, `keyword` (fixed width), ^{superscript}, ^_{subscript}, ~{overline}
#       (an active low signal), \* a star,
#       \` a backquote, \\ a backslash.
#
#       Uses reportlab and the Liberation fonts.
#

import sys, re, os
from reportlab.lib.pagesizes import A5, A4
from reportlab.lib.units import mm
from reportlab.lib.styles import ParagraphStyle
from reportlab.lib.colors import black, Color
from reportlab.lib.enums import TA_JUSTIFY, TA_CENTER, TA_LEFT
from reportlab.platypus import (BaseDocTemplate, PageTemplate, Frame, Paragraph, Spacer, Table, TableStyle,
                                KeepTogether, PageBreak, Preformatted, ListFlowable, ListItem, Flowable, Image)
from reportlab.platypus.tableofcontents import TableOfContents
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.pdfbase.pdfmetrics import registerFontFamily, stringWidth

def font(file, dirs):
    """The first of dirs that holds file (Debian keeps fonts under truetype/, Arch does not)."""
    for d in dirs:
        if os.path.exists(d + file): return d + file
    sys.exit("typeset.py : font %s not found in %s" % (file, ", ".join(dirs)))
LIB = ["/usr/share/fonts/truetype/liberation/", "/usr/share/fonts/liberation/"]
for name, file in [("S", "LiberationSans-Regular"), ("SB", "LiberationSans-Bold"), ("SI", "LiberationSans-Italic"),
                   ("SBI", "LiberationSans-BoldItalic"), ("M", "LiberationMono-Regular"), ("MB", "LiberationMono-Bold")]:
    pdfmetrics.registerFont(TTFont(name, font(file + ".ttf", LIB)))
pdfmetrics.registerFont(TTFont("DJ", font("DejaVuSans.ttf", ["/usr/share/fonts/truetype/dejavu/", "/usr/share/fonts/TTF/"])))
registerFontFamily("S", normal="S", bold="SB", italic="SI", boldItalic="SBI")
registerFontFamily("M", normal="M", bold="MB", italic="M", boldItalic="MB")

GREY = Color(0.35, 0.35, 0.35)
SHADE = Color(0.93, 0.93, 0.93)
PAGE = A5                                                                           # Set from % page : before building.
BREAKS = True                                                                       # % chapters : continuous turns it off.
ST = {
    "body": ParagraphStyle("body", fontName="S", fontSize=9.2, leading=12.4, alignment=TA_JUSTIFY, spaceAfter=5),
    "title": ParagraphStyle("title", fontName="SB", fontSize=20, leading=25, alignment=TA_LEFT, spaceAfter=4),
    "subtitle": ParagraphStyle("subtitle", fontName="S", fontSize=11, leading=14, textColor=GREY, spaceAfter=4),
    "author": ParagraphStyle("author", fontName="SI", fontSize=9.5, leading=12, textColor=GREY, spaceAfter=4),
    "tnote": ParagraphStyle("tnote", fontName="S", fontSize=8, leading=10.5, textColor=GREY, spaceBefore=10),
    "h1": ParagraphStyle("h1", keepWithNext=1, fontName="SB", fontSize=15, leading=19, spaceAfter=8),
    "h2": ParagraphStyle("h2", keepWithNext=1, fontName="SB", fontSize=11, leading=14, spaceBefore=9, spaceAfter=4),
    "h3": ParagraphStyle("h3", keepWithNext=1, fontName="SBI", fontSize=9.5, leading=12.5, spaceBefore=6, spaceAfter=3),
    "note": ParagraphStyle("note", fontName="S", fontSize=8.6, leading=11.5, leftIndent=8 * mm, spaceAfter=5, alignment=TA_JUSTIFY),
    "item": ParagraphStyle("item", fontName="S", fontSize=9.2, leading=12.4, alignment=TA_JUSTIFY),
    "cell": ParagraphStyle("cell", fontName="S", fontSize=7.8, leading=9.6),
    "cellh": ParagraphStyle("cellh", fontName="SB", fontSize=7.8, leading=9.6),
    "code": ParagraphStyle("code", fontName="M", fontSize=7.8, leading=9.6),
    "toc1": ParagraphStyle("toc1", fontName="SB", fontSize=9, leading=12, leftIndent=0),
    "toc2": ParagraphStyle("toc2", fontName="S", fontSize=8.4, leading=10.8, leftIndent=6 * mm),
    "toch": ParagraphStyle("toch", fontName="SB", fontSize=15, leading=19, spaceAfter=8),
}

def inline(t):
    """Escape, then **bold**, *italic*, `code`, ^{sup}, ^_{sub}, ~{overline}."""
    t = t.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")
    t = t.replace("\\\\", "\x02").replace("\\*", "\x01").replace("\\`", "\x03").replace("\\|", "|")
    codes = []                                                                      # `code` is kept out of the markup
    def keep(m):
        codes.append('<font name="M" size="8.4">' + m.group(1) + "</font>"); return "\x00%d\x00" % (len(codes) - 1)
    t = re.sub(r"`([^`]+)`", keep, t)
    t = re.sub(r"\*\*(.+?)\*\*", r"<b>\1</b>", t)
    t = re.sub(r"(?<![\w*])\*(?!\s)(.+?)(?<!\s)\*(?![\w*])", r"<i>\1</i>", t)
    t = re.sub(r"\^_\{(.+?)\}", r'<sub rise="2" size="6.5">\1</sub>', t)
    t = re.sub(r"\^\{(.+?)\}", r'<super rise="3" size="6.5">\1</super>', t)
    t = re.sub(r"~\{(.+?)\}", r'<u offset="0.8*F" width="0.06*F">\1</u>', t)
    t = re.sub(r"([←-⇿─-➿])", r'<font name="DJ">\1</font>', t)
    t = re.sub("\x00(\\d+)\x00", lambda m: codes[int(m.group(1))], t)
    return t.replace("\x01", "*").replace("\x02", "\\").replace("\x03", "`")

class Heading(Paragraph):
    def __init__(self, text, style, level):
        Paragraph.__init__(self, inline(text), style)
        self.level, self.plain = level, re.sub(r"[`*]", "", text)

class Doc(BaseDocTemplate):
    def __init__(self, out, title, **k):
        BaseDocTemplate.__init__(self, out, pagesize=PAGE, title=title, **k)
        self.manual = title; self.n = 0
        frame = Frame(14 * mm, 14 * mm, PAGE[0] - 28 * mm, PAGE[1] - 27 * mm, id="f", leftPadding=0, rightPadding=0)
        self.addPageTemplates([PageTemplate("p", [frame], onPage=self.decorate)])
    def beforeDocument(self):
        self.n = 0                                                                  # (Each pass : the same keys.)
        self.outline = -1
    def decorate(self, c, doc):
        c.saveState(); c.setFont("S", 7); c.setFillColor(GREY)
        if doc.page > 1:
            c.drawCentredString(PAGE[0] / 2, 8 * mm, str(doc.page))
            c.drawString(14 * mm, PAGE[1] - 9 * mm, self.manual)
        c.restoreState()
    def afterFlowable(self, f):
        if isinstance(f, Heading) and f.level <= 2:
            self.n += 1; key = "h%d" % self.n
            self.canv.bookmarkPage(key)
            level = min(f.level - 1, self.outline + 1)                             # (No skipped outline levels.)
            self.outline = level
            self.canv.addOutlineEntry(f.plain, key, level)
            self.notify("TOCEntry", (f.level - 1, f.plain, self.page, key))

def table(rows):
    body = [r for r in rows if not re.fullmatch(r"\|[\s:|-]+\|?", r.strip())]
    rules = [i for i, r in enumerate(rows) if re.fullmatch(r"\|[\s:|-]+\|?", r.strip())]
    cells = [[c.strip() for c in re.split(r"(?<!\\)\|", r.strip().strip("|"))] for r in body]   # \| is a bar in a cell
    n = max(len(r) for r in cells)
    cells = [r + [""] * (n - len(r)) for r in cells]
    data = [[Paragraph(inline(c), ST["cellh"] if i == 0 else ST["cell"]) for c in r] for i, r in enumerate(cells)]
    width = PAGE[0] - 28 * mm
    def width_of(c):                                                                # Fixed width text is wider
        plain = re.sub(r"`[^`]*`", "", c); code = "".join(re.findall(r"`([^`]*)`", c))
        plain = re.sub(r"[~^]_?\{(.*?)\}", r"\1", plain)
        return len(re.sub(r"[*]", "", plain)) + len(code) * 1.35 + 1
    weights = [min(45, max(4, max(width_of(r[j]) for r in cells))) for j in range(n)]   # (Long text wraps.)
    cap = sum(weights)
    cols = [width * w / cap for w in weights]
    minw = 9 * mm
    if min(cols) < minw and n * minw < width:
        short = [j for j in range(n) if cols[j] < minw]
        extra = sum(minw - cols[j] for j in short)
        rest = [j for j in range(n) if j not in short]
        total = sum(cols[j] for j in rest)
        for j in short: cols[j] = minw
        for j in rest: cols[j] -= extra * cols[j] / total
    def word(c, f):                                                                 # The longest word : it can't wrap
        return max([stringWidth(w, f.fontName, f.fontSize) for w in re.sub(r"[*`]", "", c).split()] + [0]) + 6.5
    need = [min(max(word(r[j], ST["cellh"] if i == 0 else ST["cell"]) for i, r in enumerate(cells)), width / n) for j in range(n)]
    short = [j for j in range(n) if cols[j] < need[j]]
    if short:
        extra = sum(need[j] - cols[j] for j in short)
        rest = [j for j in range(n) if j not in short and cols[j] - need[j] > 0]
        spare = sum(cols[j] - need[j] for j in rest)
        if rest and spare > extra:
            for j in short: cols[j] = need[j]
            for j in rest: cols[j] -= extra * (cols[j] - need[j]) / spare
    t = Table(data, colWidths=cols, repeatRows=1)
    style = [("GRID", (0, 0), (-1, -1), 0.4, GREY), ("BACKGROUND", (0, 0), (-1, 0), SHADE), ("VALIGN", (0, 0), (-1, -1), "TOP"),
             ("LEFTPADDING", (0, 0), (-1, -1), 2.5), ("RIGHTPADDING", (0, 0), (-1, -1), 2.5),
             ("TOPPADDING", (0, 0), (-1, -1), 1.5), ("BOTTOMPADDING", (0, 0), (-1, -1), 2)]
    t.setStyle(TableStyle(style))
    return [Spacer(1, 1.5 * mm), t, Spacer(1, 3 * mm)]

def listing(lines):
    rows = [[Preformatted("\n".join(lines[i:i + 8]), ST["code"])] for i in range(0, len(lines), 8)]
    t = Table(rows, colWidths=[PAGE[0] - 28 * mm], splitByRow=1)                     # (Rows of 8 lines : it splits.)
    t.setStyle(TableStyle([("BACKGROUND", (0, 0), (-1, -1), SHADE), ("LEFTPADDING", (0, 0), (-1, -1), 5),
                           ("TOPPADDING", (0, 0), (-1, -1), 0), ("BOTTOMPADDING", (0, 0), (-1, -1), 0),
                           ("TOPPADDING", (0, 0), (-1, 0), 3), ("BOTTOMPADDING", (0, -1), (-1, -1), 4)]))
    return [t, Spacer(1, 3 * mm)]

def figure(path, caption):
    from PIL import Image as PILImage
    im = PILImage.open(path)
    w, h = im.size
    width = PAGE[0] - 28 * mm; height = PAGE[1] - 50 * mm
    scale = min(width / w, height / h)
    dpi = im.info.get("dpi")                                                        # One that gives its resolution
    if dpi and dpi[0] > 1: scale = min(scale, 72.0 / dpi[0])                        # is printed at its size, or smaller
    out = [Spacer(1, 2 * mm), Image(path, w * scale, h * scale)]
    if caption:
        out.append(Paragraph(inline(caption), ST["tnote"]))
    return [KeepTogether(out), Spacer(1, 3 * mm)]

def build(src, out):
    global PAGE, BREAKS
    lines = open(src, encoding="utf-8").read().split("\n")
    for l in lines:
        m = re.match(r"%\s*page\s*:\s*(\w+)", l)
        if m:
            PAGE = A4 if m.group(1).upper() == "A4" else A5
        if re.match(r"%\s*chapters\s*:\s*continuous", l):
            BREAKS = False
    meta, story, para, items = {}, [], [], []
    def flush():
        nonlocal para, items
        if para:
            story.append(Paragraph(inline(" ".join(para)), ST["body"])); para = []
        if items:
            def numbered(t):                                                        # "**3.** ..." or "**(3)** ..." : the number is the bullet
                m = re.match(r"\*\*(\d+\.|\(\w+\))\*\*\s*(.*)", t, re.S)
                return (m.group(1), m.group(2)) if m else ("•", t)
            story.append(ListFlowable([ListItem(Paragraph(inline(t), ST["item"]), leftIndent=6 * mm, value=v)
                                       for v, t in map(numbered, items)], bulletType="bullet", start="•", leftIndent=5 * mm,
                                      bulletFontName="S", bulletFontSize=8, spaceAfter=5))
            items = []
    i = 0; body = []
    while i < len(lines):
        l = lines[i].rstrip()
        m = re.match(r"%\s*(\w+)\s*:\s*(.*)", l)
        if m and not body:
            meta.setdefault(m.group(1), []).append(m.group(2)); i += 1; continue
        body.append(l); i += 1
    lines = body; i = 0
    while i < len(lines):
        l = lines[i]
        if l.startswith("```"):
            flush(); j = i + 1
            while j < len(lines) and not lines[j].startswith("```"): j += 1
            story += listing(lines[i + 1:j]); i = j + 1; continue
        if l.startswith("|"):
            flush(); j = i
            while j < len(lines) and lines[j].startswith("|"): j += 1
            story += table(lines[i:j]); i = j; continue
        m = re.match(r"(#{1,3})\s+(.*)", l)
        if m:
            flush(); lv = len(m.group(1))
            if lv == 1 and story and BREAKS: story.append(PageBreak())
            story.append(Heading(m.group(2), ST["h%d" % lv], lv)); i += 1; continue
        if l.strip() == "~~~": flush(); story.append(PageBreak()); i += 1; continue
        m = re.match(r"!\[(.*)\]\((.+)\)\s*$", l)
        if m:
            flush(); story += figure(os.path.join(os.path.dirname(src), m.group(2)), m.group(1)); i += 1; continue
        if l.startswith("- "):
            if para: flush()
            items.append(l[2:]); i += 1; continue
        if l.startswith("  ") and items and l.strip():
            items[-1] += " " + l.strip(); i += 1; continue
        if l.startswith("> "):
            flush(); text = [l[2:]]; i += 1
            while i < len(lines) and lines[i].startswith("> "): text.append(lines[i][2:]); i += 1
            story.append(Paragraph(inline(" ".join(text)), ST["note"])); continue
        if not l.strip(): flush(); i += 1; continue
        if items: flush()
        para.append(l.strip()); i += 1
    flush()
    title = meta.get("title", ["Manual"])[0]
    front = [Paragraph(inline(title), ST["title"])]
    for k in ("subtitle", "author"):
        for v in meta.get(k, []): front.append(Paragraph(inline(v), ST[k]))
    for v in meta.get("note", []): front.append(Paragraph(inline(v), ST["tnote"]))
    toc = TableOfContents(levelStyles=[ST["toc1"], ST["toc2"]], dotsMinLevel=0)
    heads = sum(1 for f in story if isinstance(f, Heading) and f.level <= 2)
    front += [Spacer(1, 8 * mm)]
    if heads >= 4:
        if heads > 22 and PAGE == A5:                                               # (A long contents : closer lines.)
            ST["toc1"].leading = ST["toc2"].leading = 10
        front += [Paragraph("Contents", ST["h2"]), toc, PageBreak()]
    doc = Doc(out, title, author=meta.get("publisher", [""])[0], subject="Typeset from a scan of the original")
    doc.multiBuild(front + story)

if __name__ == "__main__":
    build(sys.argv[1], sys.argv[2])
