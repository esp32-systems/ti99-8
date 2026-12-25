// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      as9995.c
//      Purpose :   TMS9900 / TMS9995 assembler for the TI-99/8 system source, in its
//                  reformatted form (rom-source : lower case mnemonics, PascalCase
//                  names, ; comments). Like 64tass, it is given a list of files and assembles
//                  them in order into one address space : there is no linker or link file.
//      Date :      18th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      as9995 [-l listing] [-s symbols] [-I folder]... item...
//
//      The items, in order :
//
//          -o <file>               Code from here goes into this output file.
//          -f <size>[,<byte>]      Pad the current output file to size bytes (with byte, 0 if
//                                  not given). Without it the file ends at its last byte.
//          -c <block>              End each block bytes of the current output file with the
//                                  CRC-16/CCITT (>1021, from >FFFF, high byte first) of the
//                                  rest of the block, as every 99/8 ROM page (8K) and GROM (6K)
//                                  is.
//          -a <address>[=<offset>] The files after this start at address, written at offset
//                                  in the output file (offset = address if not given).
//          <file>                  A source file : a module, starting on a word after the one
//                                  before it (as TI's task builder placed them).
//
//      Numbers are decimal, or hex as >2000, $2000 or 0x2000.
//
//      Each source file is a module : its names are its own, but for those it DEFs, which the
//      others can use by REFing them. COPY includes a file : the last part of its name (COPY
//      Pcd2.baslcp.src.Equate99 is equate99.asm), looked for in the -I folders and the folders
//      of the source files, or as the one file whose name starts with it.
//
//      The language is TI's assembler's, with two changes : names can be longer than six
//      characters, and case does not matter (but in strings). A .gpl file is GPL, in the
//      language of TI's GPL assembler (see the GPL section) : ?COPY includes a .gpl file.
//
//      TI's assembler rules kept : expressions are worked out left to right (no precedence),
//      on 16 bit words ; a bare operand is a register if its value is 0-15 and not an
//      address, else a memory address (MOV R1,SAVTYP is MOV R1,@SAVTYP) ; an @ before an
//      immediate is ignored ; DATA and instructions start on a word, BYTE and TEXT do not.
//
//      The listing (-l) has each line's address and the bytes it made. The symbols file (-s)
//      has the DEF'd names, as equates.
//
// *******************************************************************************************

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define MAXPASSES   	(32)
#define HASHSIZE    	(1024)
#define MAXINCLUDE  	(32)

// *******************************************************************************************
//
//                                      Data structures
//
// *******************************************************************************************

typedef struct _line {                                                          // One source line.
    char *text;                                                                 // As read.
    const char *file;                                                           // Where from.
    int number;
    char *label, *mnemonic, *operands;                                          // Its fields (lower
} LINE;                                                                         // case but strings).

typedef struct _symbol {
    char *name;                                                                 // Lower case.
    int value, address;                                                         // address : a label.
    int pass;                                                                   // Last pass defined.
    const char *file;
    int number;
    struct _symbol *next;
} SYMBOL;

typedef struct _table {
    SYMBOL *bucket[HASHSIZE];
} TABLE;

typedef struct _module {
    const char *path;
    LINE *lines;
    int count, capacity;
    TABLE symbols;                                                              // Its own names.
    TABLE refs;                                                                 // Names it REFs.
    TABLE dxops;                                                                // DXOP mnemonics.
    int gpl;                                                                    // GPL, not TMS9995.
} MODULE;

typedef struct _image {                                                         // An output file.
    const char *path;
    unsigned char *data, *used;
    int capacity, high;                                                         // high : one past
    int fill, fillByte;                                                         // the last byte.
    int crc;                                                                    // -c block size.
} IMAGE;

enum { ITEM_OUTPUT, ITEM_FILL, ITEM_ORIGIN, ITEM_MODULE };

typedef struct _item {
    int type, value, offset, image, module;
} ITEM;

// *******************************************************************************************
//
//                                          State
//
// *******************************************************************************************

static MODULE *modules;
static int moduleCount;
static IMAGE *images;
static int imageCount;
static ITEM *items;
static int itemCount;
static const char *includes[MAXINCLUDE];
static int includeCount;
static const char *folders[256];                                                // Of the sources.
static int folderCount;
static TABLE definitions;                                                       // DEF : value is the
                                                                                // module number.
static int pass, final, changed, errors;
static LINE *line;
static IMAGE *image;
static int lc, delta, absolute, savedLc, moduleBase;
static FILE *listing;
static int listOff;
static unsigned char lineBytes[16];
static int lineByteCount, lineByteTotal, lineStart;
static int gplLoading;                                                          // Reading GPL.
static struct _module *module;                                                  // Being assembled.

// *******************************************************************************************
//
//                                         Utilities
//
// *******************************************************************************************

static void *allocate(size_t size) {
    void *p = calloc(1, size);
    if (p == NULL) { fprintf(stderr, "as9995 : out of memory\n"); exit(2); }
    return p;
}

static char *copyString(const char *s, int length) {
    char *p = allocate(length + 1);
    memcpy(p, s, length);
    return p;
}

static void fatal(const char *format, ...) {
    va_list args;
    va_start(args, format);
    fprintf(stderr, "as9995 : ");
    vfprintf(stderr, format, args);
    fprintf(stderr, "\n");
    va_end(args);
    exit(2);
}

static void error(const char *format, ...) {                                    // Reported on the
    va_list args;                                                               // last pass only.
    if (!final) return;
    va_start(args, format);
    if (line != NULL) fprintf(stderr, "%s:%d: ", line->file, line->number);
    fprintf(stderr, "error : ");
    vfprintf(stderr, format, args);
    fprintf(stderr, "\n");
    va_end(args);
    errors++;
}

static int number(const char *s, int *value) {                                  // A command line
    char *end;                                                                  // number.
    long v;
    if (*s == '>' || *s == '$') v = strtol(s + 1, &end, 16);
    else v = strtol(s, &end, 0);
    *value = (int)v;
    return *s != '\0' && *end == '\0';
}

// *******************************************************************************************
//
//                                       Symbol tables
//
// *******************************************************************************************

static unsigned hash(const char *name) {
    unsigned h = 5381;
    while (*name) h = h * 33 + (unsigned char)*name++;
    return h % HASHSIZE;
}

static SYMBOL *find(TABLE *t, const char *name) {
    SYMBOL *s;
    for (s = t->bucket[hash(name)]; s != NULL; s = s->next)
        if (strcmp(s->name, name) == 0) return s;
    return NULL;
}

static SYMBOL *add(TABLE *t, const char *name) {
    SYMBOL *s = find(t, name);
    if (s == NULL) {
        unsigned h = hash(name);
        s = allocate(sizeof(SYMBOL));
        s->name = copyString(name, strlen(name));
        s->next = t->bucket[h];
        t->bucket[h] = s;
    }
    return s;
}

// *******************************************************************************************
//
//                                      Reading the source
//
// *******************************************************************************************

static int nameChar(int c) {
    return isalnum(c) || c == '$' || c == '_' || c == '.' || c == '#' || c == '?' || c == '!' ||
           (c == '%' && (gplLoading || (module != NULL && module->gpl)));
}

static void split(LINE *l) {                                                    // The fields : label,
    char *p = l->text, *start;                                                  // mnemonic, operands.
    int quoted = 0;
    l->label = l->mnemonic = l->operands = "";
    if (*p == ';' || *p == '*' || *p == '\0') return;                           // A comment.
    if (!isspace((unsigned char)*p)) {
        start = p;
        while (*p && !isspace((unsigned char)*p) && *p != ';') p++;
        l->label = copyString(start, p - start);
        for (start = l->label; *start; start++) *start = tolower((unsigned char)*start);
    }
    while (isspace((unsigned char)*p)) p++;
    if (*p == ';' || *p == '\0') return;
    start = p;
    while (*p && !isspace((unsigned char)*p) && *p != ';') p++;
    l->mnemonic = copyString(start, p - start);
    while (*p == ' ' || *p == '\t') p++;
    start = p;                                                                  // Operands : to a
    while (*p && (quoted || (!isspace((unsigned char)*p) && *p != ';'))) {      // space or ; outside
        if (*p == '\'') quoted = !quoted;                                       // quotes.
        p++;
    }
    l->operands = copyString(start, p - start);
    for (p = l->mnemonic; *p; p++) *p = tolower((unsigned char)*p);
    for (p = l->operands, quoted = 0; *p; p++) {
        if (*p == '\'') quoted = !quoted;
        if (!quoted) *p = tolower((unsigned char)*p);
    }
}

static int gplString(const char *p, const char *start) {                       // The length of a
    const char *q = p - 1;                                                      // GPL :string: at p
    int n = 1;                                                                  // (:: is a :), or 0.
    if (*p != ':') return 0;
    while (q >= start && *q == ' ') q--;
    if (q >= start && strchr(",(+-*/", *q) == NULL && !(p > start && p[-1] == ' ')) return 0;
    for (;;) {
        if (p[n] == '\0') return 0;
        if (p[n] == ':') {
            if (p[n + 1] == ':' && p[n + 2] != '\0' && p[n + 2] != ' ' && p[n + 2] != ',') { n += 2; continue; }
            return n + 1;
        }
        n++;
    }
}

static void splitGpl(LINE *l) {                                                 // GPL : the operands
    char *p = l->text, *start, *end;                                            // run to a ; outside
    int quoted = 0;                                                             // 'strings' and
    l->label = l->mnemonic = l->operands = "";                                  // :strings:.
    if (*p == ';' || *p == '*' || *p == '\0') return;
    if (!isspace((unsigned char)*p)) {
        start = p;
        while (*p && !isspace((unsigned char)*p)) p++;
        l->label = copyString(start, p - start);
    }
    while (isspace((unsigned char)*p)) p++;
    if (*p == ';' || *p == '\0') goto lower;
    start = p;
    while (*p && !isspace((unsigned char)*p)) p++;
    l->mnemonic = copyString(start, p - start);
    while (*p == ' ' || *p == '\t') p++;
    start = p;
    while (*p) {
        int n;
        if (*p == '\'') quoted = !quoted;
        else if (!quoted && (n = gplString(p, start)) > 0) { p += n; continue; }
        else if (!quoted && *p == ';') {
            if (strcasecmp(l->mnemonic, "fmt") == 0) {
                const char *q = p + 1;                                          // FMT : a ; at the end
                while (*q == ' ') q++;                                          // goes on to the next
                if (*q == '\0') { p++; continue; }                              // line.
            }
            break;
        }
        p++;
    }
    end = p;
    while (end > start && isspace((unsigned char)end[-1])) end--;
    l->operands = copyString(start, end - start);
lower:
    for (p = l->label; *p; p++) *p = tolower((unsigned char)*p);
    for (p = l->mnemonic; *p; p++) *p = tolower((unsigned char)*p);
    for (p = l->operands, quoted = 0; *p; p++) {
        int n;
        if (*p == '\'') quoted = !quoted;
        else if (!quoted && (n = gplString(p, l->operands)) > 0) { p += n - 1; continue; }
        if (!quoted) *p = tolower((unsigned char)*p);
    }
}

static char *folderOf(const char *path) {
    const char *slash = strrchr(path, '/');
    return slash == NULL ? copyString(".", 1) : copyString(path, slash - path);
}

static char *locate(const char *operand, const char *extension) {             // A COPY's file.
    char name[256], *p, *found = NULL;
    const char *start = operand;
    int i, length, matches = 0;
    char path[1024];
    while (*start == '"' || *start == '\'') start++;
    length = strlen(start);
    while (length > 0 && (start[length - 1] == '"' || start[length - 1] == '\'')) length--;
    for (i = length - 1; i >= 0 && start[i] != '.'; i--) {}
    snprintf(name, sizeof(name), "%.*s", length - i - 1, start + i + 1);
    for (p = name; *p; p++) *p = (*p == '$') ? '_' : tolower((unsigned char)*p);
    for (i = 0; i < includeCount + folderCount; i++) {                          // name.asm
        const char *folder = i < includeCount ? includes[i] : folders[i - includeCount];
        FILE *f;
        snprintf(path, sizeof(path), "%s/%s%s", folder, name, extension);
        if ((f = fopen(path, "r")) != NULL) { fclose(f); return copyString(path, strlen(path)); }
    }
    for (i = 0; i < includeCount + folderCount; i++) {                          // Or the one file
        const char *folder = i < includeCount ? includes[i] : folders[i - includeCount];
        char command[1200];                                                     // that starts with
        FILE *f;                                                                // it.
        snprintf(command, sizeof(command), "ls '%s' 2>/dev/null", folder);
        if ((f = popen(command, "r")) == NULL) continue;
        while (fgets(path, sizeof(path), f) != NULL) {
            path[strcspn(path, "\n")] = '\0';
            if (strncmp(path, name, strlen(name)) == 0 && strlen(path) > 4 &&
                strcmp(path + strlen(path) - 4, extension) == 0) {
                char full[1100];
                snprintf(full, sizeof(full), "%s/%s", folder, path);
                if (found == NULL || strcmp(found, full) != 0) {
                    matches++;
                    found = copyString(full, strlen(full));
                }
            }
        }
        pclose(f);
    }
    return matches == 1 ? found : NULL;
}

static void load(MODULE *m, const char *path, int depth) {                      // A file's lines,
    FILE *f = fopen(path, "r");                                                 // with its COPYs.
    char buffer[1024];
    int number = 0;
    const char *file = copyString(path, strlen(path));
    if (f == NULL) fatal("cannot open %s", path);
    if (depth > 8) fatal("%s : COPY nested too deep", path);
    while (fgets(buffer, sizeof(buffer), f) != NULL) {
        LINE *l;
        buffer[strcspn(buffer, "\r\n")] = '\0';
        if (m->count == m->capacity) {
            m->capacity = m->capacity ? m->capacity * 2 : 1024;
            m->lines = realloc(m->lines, m->capacity * sizeof(LINE));
            if (m->lines == NULL) fatal("out of memory");
        }
        l = &m->lines[m->count++];
        l->text = copyString(buffer, strlen(buffer));
        l->file = file;
        l->number = ++number;
        if (m->gpl) {
            gplLoading = 1;
            if (buffer[0] == '?') {                                             // ?COPY, ?DIRECTORY
                char *space = strchr(buffer, ' ');
                l->label = l->operands = "";
                l->mnemonic = "";
                if (space != NULL && strncasecmp(buffer, "?copy", 5) == 0) {
                    char *included = locate(space + 1, ".gpl");
                    if (included == NULL) fatal("%s:%d: cannot find %s", path, number, buffer);
                    l->mnemonic = "?copy";
                    load(m, included, depth + 1);
                }
                continue;
            }
            splitGpl(l);
            if (strcmp(l->mnemonic, "fmt") == 0) {                              // FMT ... ; goes on.
                int k = (int)(l - m->lines);
                char next[1024];
                while (strlen(m->lines[k].operands) > 0 &&
                       m->lines[k].operands[strlen(m->lines[k].operands) - 1] == ';' &&
                       fgets(next, sizeof(next), f) != NULL) {
                    char *joined, *s = next;
                    LINE save = m->lines[k];
                    next[strcspn(next, "\r\n")] = '\0';
                    if (m->count == m->capacity) {
                        m->capacity *= 2;
                        m->lines = realloc(m->lines, m->capacity * sizeof(LINE));
                        if (m->lines == NULL) fatal("out of memory");
                    }
                    l = &m->lines[m->count++];
                    l->text = copyString(next, strlen(next));
                    l->file = file;
                    l->number = ++number;
                    l->label = l->mnemonic = l->operands = "";
                    while (*s == ' ' || *s == '\t') s++;
                    {
                        LINE probe = { s, file, 0, "", "", "" };
                        char fake[1100];
                        snprintf(fake, sizeof(fake), " fmt %s", s);
                        probe.text = fake;
                        splitGpl(&probe);
                        s = probe.operands;
                    }
                    joined = allocate(strlen(save.operands) + strlen(s) + 2);
                    sprintf(joined, "%.*s,%s", (int)strlen(save.operands) - 1, save.operands, s);
                    m->lines[k].operands = joined;
                }
            }
            continue;
        }
        split(l);
        if (strcmp(l->mnemonic, "copy") == 0) {
            char *included = locate(l->operands, ".asm");
            if (included == NULL) fatal("%s:%d: cannot find COPY %s", path, number, l->operands);
            load(m, included, depth + 1);
        }
    }
    gplLoading = 0;
    fclose(f);
}

static void names(const char *operands, void (*each)(const char *name)) {      // A DEF / REF list.
    char name[128];
    const char *p = operands;
    while (*p) {
        int n = 0;
        while (*p && *p != ',') { if (n < 127) name[n++] = *p; p++; }
        name[n] = '\0';
        if (n > 0) each(name);
        if (*p == ',') p++;
    }
}

static int loading;                                                             // The module being
                                                                                // read.
static void addDefinition(const char *name) {
    SYMBOL *s = find(&definitions, name);
    if (s != NULL && s->value != loading)
        fatal("%s is DEF'd by both %s and %s", name, modules[s->value].path, modules[loading].path);
    s = add(&definitions, name);
    s->value = loading;
}

static void addReference(const char *name) {
    add(&modules[loading].refs, name);
}

static void prepare(void) {                                                     // DEF, REF and DXOP :
    int i, k;                                                                   // known before the
    for (i = 0; i < moduleCount; i++) {                                         // passes.
        MODULE *m = &modules[i];
        loading = i;
        for (k = 0; k < m->count; k++) {
            LINE *l = &m->lines[k];
            if (strcmp(l->mnemonic, "end") == 0) break;
            if (strcmp(l->mnemonic, "def") == 0) names(l->operands, addDefinition);
            if (strcmp(l->mnemonic, "ref") == 0 || strcmp(l->mnemonic, "sref") == 0)
                names(l->operands, addReference);
            if (strcmp(l->mnemonic, "dxop") == 0) {
                char *comma = strchr(l->operands, ',');
                SYMBOL *s;
                if (comma == NULL) fatal("%s:%d: DXOP needs a name and a number", l->file, l->number);
                *comma = '\0';
                s = add(&m->dxops, l->operands);
                s->value = atoi(comma + 1);
                *comma = ',';
            }
        }
    }
}

// *******************************************************************************************
//
//                                         Expressions
//
// *******************************************************************************************

typedef struct _value {
    int value;                                                                  // 16 bits.
    int address;                                                                // A label's value.
    int undefined;                                                              // Not known yet.
} VALUE;

static const char *ep;                                                          // The cursor.
static int expressionError;

static VALUE expression(void);

static VALUE symbol(const char *name) {
    VALUE v = { 0, 0, 0 };
    SYMBOL *s;
    if (name[0] == 'r' && name[1] != '\0') {                                    // R0-R15.
        char *end;
        long r = strtol(name + 1, &end, 10);
        if (*end == '\0' && isdigit((unsigned char)name[1]) && r >= 0 && r <= 15) {
            v.value = (int)r;
            return v;
        }
    }
    s = find(&module->symbols, name);
    if (s != NULL && s->pass > 0) {
        v.value = s->value;
        v.address = s->address;
        return v;
    }
    if (find(&module->refs, name) != NULL) {                                    // Another module's.
        SYMBOL *d = find(&definitions, name);
        if (d != NULL) {
            s = find(&modules[d->value].symbols, name);
            if (s != NULL && s->pass > 0) {
                v.value = s->value;
                v.address = 1;                                                  // (Always memory.)
                return v;
            }
        }
        if (final) error("%s is REF'd but no module DEFs it", name);
        v.undefined = 1;
        v.address = 1;
        return v;
    }
    if (module->gpl) {                                                          // GPL's own : the
        static const char *names[] = { "cb", "ypt", "xpt", NULL };              // character buffer,
        int k;                                                                  // the screen row and
        for (k = 0; names[k] != NULL; k++)                                      // column.
            if (strcmp(name, names[k]) == 0) { v.value = 0x7D + k; return v; }
    }
    if (final) error("unknown name %s", name);
    v.undefined = 1;
    return v;
}

static VALUE term(void) {
    VALUE v = { 0, 0, 0 };
    char name[128];
    int n = 0;
    while (*ep == ' ') ep++;
    if (*ep == '-' || *ep == '+') {                                             // Unary.
        int negate = (*ep++ == '-');
        v = term();
        if (negate) { v.value = (-v.value) & 0xFFFF; v.address = 0; }
        return v;
    }
    if (*ep == '(') {
        ep++;
        v = expression();
        if (*ep != ')') { expressionError = 1; return v; }
        ep++;
        return v;
    }
    if (*ep == '>') {                                                           // Hex.
        ep++;
        if (!isxdigit((unsigned char)*ep)) { expressionError = 1; return v; }
        while (isxdigit((unsigned char)*ep)) {
            int c = tolower((unsigned char)*ep++);
            v.value = (v.value * 16 + (isdigit(c) ? c - '0' : c - 'a' + 10)) & 0xFFFF;
        }
        return v;
    }
    if (isdigit((unsigned char)*ep)) {
        while (isdigit((unsigned char)*ep)) v.value = (v.value * 10 + (*ep++ - '0')) & 0xFFFF;
        return v;
    }
    if (module != NULL && module->gpl) {
        if (*ep == '#') { ep++; return term(); }                                // (# : a word.)
        if (*ep == '&') {                                                       // Binary.
            ep++;
            while (*ep == '0' || *ep == '1') v.value = (v.value * 2 + (*ep++ - '0')) & 0xFFFF;
            return v;
        }
        if (*ep == ':') {                                                       // :A: or :AB:
            int n = gplString(ep, ep), count = 0, k;
            if (n == 0) { expressionError = 1; return v; }
            for (k = 1; k < n - 1; k++) {
                if (ep[k] == ':' ) k++;
                v.value = ((v.value << 8) | (unsigned char)ep[k]) & 0xFFFF;
                count++;
            }
            if (count > 2) expressionError = 1;
            ep += n;
            return v;
        }
    }
    if (*ep == '\'') {                                                          // 'A' or 'AB'.
        int count = 0;
        ep++;
        for (;;) {
            if (*ep == '\0') { expressionError = 1; return v; }
            if (*ep == '\'') {
                if (ep[1] != '\'') { ep++; break; }
                ep++;
            }
            v.value = ((v.value << 8) | (unsigned char)*ep++) & 0xFFFF;
            count++;
        }
        if (count > 2) expressionError = 1;
        return v;
    }
    if (*ep == '$' && !nameChar((unsigned char)ep[1])) {                        // The location.
        ep++;
        v.value = lc & 0xFFFF;
        v.address = !absolute;
        return v;
    }
    while (nameChar((unsigned char)*ep)) {
        if (n < 127) name[n++] = *ep;
        ep++;
    }
    name[n] = '\0';
    if (n == 0) { expressionError = 1; return v; }
    return symbol(name);
}

static VALUE expression(void) {                                                 // Left to right.
    VALUE v = term(), w;
    for (;;) {
        char op;
        while (*ep == ' ') ep++;
        op = *ep;
        if (op != '+' && op != '-' && op != '*' && op != '/') return v;
        ep++;
        w = term();
        v.undefined |= w.undefined;
        if (op == '+') {
            v.value = (v.value + w.value) & 0xFFFF;
            v.address += w.address;
        } else if (op == '-') {
            v.value = (v.value - w.value) & 0xFFFF;
            v.address -= w.address;
        } else if (op == '*') {
            v.value = (v.value * w.value) & 0xFFFF;
            v.address = 0;
        } else {
            int a = (short)v.value, b = (short)w.value;
            if (b == 0) {
                if (!v.undefined) error("division by zero");
                v.value = 0;
            } else v.value = (a / b) & 0xFFFF;
            v.address = 0;
        }
    }
}

static VALUE evaluate(const char *text) {                                       // A whole operand.
    VALUE v;
    ep = text;
    expressionError = 0;
    v = expression();
    while (*ep == ' ') ep++;
    if (expressionError || *ep != '\0') error("bad expression : %s", text);
    v.address = v.address != 0;
    return v;
}

// *******************************************************************************************
//
//                                          Output
//
// *******************************************************************************************

static void put(int b) {                                                        // One byte at lc.
    int offset = lc + delta;
    if (image == NULL) { error("code before any -o"); lc++; return; }
    if (offset < 0 || offset > 0xFFFFFF) { error("offset >%X is out of range", offset); lc++; return; }
    if (offset >= image->capacity) {
        int capacity = image->capacity ? image->capacity : 0x10000;
        while (capacity <= offset) capacity *= 2;
        image->data = realloc(image->data, capacity);
        image->used = realloc(image->used, capacity);
        if (image->data == NULL || image->used == NULL) fatal("out of memory");
        memset(image->data + image->capacity, 0, capacity - image->capacity);
        memset(image->used + image->capacity, 0, capacity - image->capacity);
        image->capacity = capacity;
    }
    if (image->used[offset] && final)
        error("writes over >%04X (offset >%X) a second time", lc & 0xFFFF, offset);
    image->data[offset] = b & 0xFF;
    image->used[offset] = 1;
    if (offset + 1 > image->high) image->high = offset + 1;
    if (lineByteCount < (int)sizeof(lineBytes)) lineBytes[lineByteCount++] = b & 0xFF;
    lineByteTotal++;
    lc++;
}

static void word(int w) {
    put(w >> 8);
    put(w);
}

static void skip(int count) {                                                   // BSS, gaps : 0.
    int offset = lc + delta;
    if (image != NULL && offset + count > image->high && count > 0) image->high = offset + count;
    lc += count;
}

static void even(void) {
    if (lc & 1) skip(1);
    if (lineByteTotal == 0) lineStart = lc;                                     // (For the listing.)
}

// *******************************************************************************************
//
//                                         Operands
//
// *******************************************************************************************

#define MAXOPERANDS 	(64)

static int operandList(const char *text, char list[][256]) {                    // Split at commas
    int count = 0, depth = 0, quoted = 0, n = 0;                                // outside quotes and
    const char *p;                                                              // brackets.
    if (*text == '\0') return 0;
    for (p = text;; p++) {
        if (*p == '\0' || (*p == ',' && !quoted && depth == 0)) {
            if (count < MAXOPERANDS) { list[count][n] = '\0'; count++; }
            n = 0;
            if (*p == '\0') break;
            continue;
        }
        if (*p == '\'') quoted = !quoted;
        if (!quoted && *p == '(') depth++;
        if (!quoted && *p == ')') depth--;
        if (count < MAXOPERANDS && n < 255) list[count][n++] = *p;
    }
    return count;
}

static char operands[MAXOPERANDS][256];

static int registerValue(const char *text, int lowest) {
    VALUE v = evaluate(text);
    if (!v.undefined && (v.address || v.value < lowest || v.value > 15)) error("%s is not a register", text);
    return v.value & 15;
}

typedef struct _general {
    int mode, reg, hasWord, word;
} GENERAL;

static int indexed(const char *text, char *before, char *inside) {              // X(Rn) : the
    int length = strlen(text), depth = 0, i;                                    // address and
    if (length == 0 || text[length - 1] != ')') return 0;                       // the register.
    for (i = length - 1; i >= 0; i--) {
        if (text[i] == ')') depth++;
        if (text[i] == '(' && --depth == 0) break;
    }
    if (i <= 0 || strchr("+-*/(", text[i - 1]) != NULL) return 0;                // A+(B) : not an
    memcpy(before, text, i);                                                    // index.
    before[i] = '\0';
    memcpy(inside, text + i + 1, length - i - 2);
    inside[length - i - 2] = '\0';
    return 1;
}

static GENERAL general(const char *text) {
    GENERAL g = { 0, 0, 0, 0 };
    char before[256], inside[256], body[256];
    int length = strlen(text);
    if (text[0] == '*') {                                                       // *Rn, *Rn+
        snprintf(body, sizeof(body), "%s", text + 1);
        g.mode = 1;
        if (length > 1 && body[strlen(body) - 1] == '+') {
            body[strlen(body) - 1] = '\0';
            g.mode = 3;
        }
        g.reg = registerValue(body, 0);
        return g;
    }
    if (text[0] == '@') text++;
    else if (!indexed(text, before, inside)) {                                  // A bare operand :
        VALUE v = evaluate(text);                                               // a register if it
        if (!v.undefined && !v.address && v.value <= 15) {                      // can be one.
            g.reg = v.value;
            return g;
        }
        g.mode = 2;
        g.hasWord = 1;
        g.word = v.value;
        return g;
    }
    g.mode = 2;
    g.hasWord = 1;
    if (indexed(text, before, inside)) {
        g.word = evaluate(before).value;
        g.reg = registerValue(inside, 1);
    } else {
        g.word = evaluate(text).value;
    }
    return g;
}

static int immediate(const char *text) {                                        // (An @ ignored.)
    return evaluate(text[0] == '@' ? text + 1 : text).value;
}

static int count(const char *text, int highest) {                               // A shift or CRU
    VALUE v = evaluate(text);                                                   // count.
    if (!v.undefined && (v.address || v.value > highest)) error("count %s is out of range", text);
    return v.value & 15;
}

// *******************************************************************************************
//
//                                        Instructions
//
// *******************************************************************************************

enum { F_TWO, F_JUMP, F_CRU, F_GREG, F_XOP, F_LDCR, F_SHIFT, F_ONE, F_NONE, F_IMM, F_IMMONLY, F_REG };

typedef struct _opcode {
    const char *name;
    int code, format;
} OPCODE;

static const OPCODE opcodes[] = {
    { "a", 0xA000, F_TWO }, { "ab", 0xB000, F_TWO }, { "c", 0x8000, F_TWO }, { "cb", 0x9000, F_TWO },
    { "s", 0x6000, F_TWO }, { "sb", 0x7000, F_TWO }, { "soc", 0xE000, F_TWO }, { "socb", 0xF000, F_TWO },
    { "szc", 0x4000, F_TWO }, { "szcb", 0x5000, F_TWO }, { "mov", 0xC000, F_TWO }, { "movb", 0xD000, F_TWO },
    { "coc", 0x2000, F_GREG }, { "czc", 0x2400, F_GREG }, { "xor", 0x2800, F_GREG },
    { "mpy", 0x3800, F_GREG }, { "div", 0x3C00, F_GREG },
    { "xop", 0x2C00, F_XOP }, { "ldcr", 0x3000, F_LDCR }, { "stcr", 0x3400, F_LDCR },
    { "blwp", 0x0400, F_ONE }, { "b", 0x0440, F_ONE }, { "x", 0x0480, F_ONE }, { "clr", 0x04C0, F_ONE },
    { "neg", 0x0500, F_ONE }, { "inv", 0x0540, F_ONE }, { "inc", 0x0580, F_ONE }, { "inct", 0x05C0, F_ONE },
    { "dec", 0x0600, F_ONE }, { "dect", 0x0640, F_ONE }, { "bl", 0x0680, F_ONE }, { "swpb", 0x06C0, F_ONE },
    { "seto", 0x0700, F_ONE }, { "abs", 0x0740, F_ONE }, { "divs", 0x0180, F_ONE }, { "mpys", 0x01C0, F_ONE },
    { "jmp", 0x1000, F_JUMP }, { "jlt", 0x1100, F_JUMP }, { "jle", 0x1200, F_JUMP }, { "jeq", 0x1300, F_JUMP },
    { "jhe", 0x1400, F_JUMP }, { "jgt", 0x1500, F_JUMP }, { "jne", 0x1600, F_JUMP }, { "jnc", 0x1700, F_JUMP },
    { "joc", 0x1800, F_JUMP }, { "jno", 0x1900, F_JUMP }, { "jl", 0x1A00, F_JUMP }, { "jh", 0x1B00, F_JUMP },
    { "jop", 0x1C00, F_JUMP },
    { "sbo", 0x1D00, F_CRU }, { "sbz", 0x1E00, F_CRU }, { "tb", 0x1F00, F_CRU },
    { "sla", 0x0A00, F_SHIFT }, { "sra", 0x0800, F_SHIFT }, { "srl", 0x0900, F_SHIFT }, { "src", 0x0B00, F_SHIFT },
    { "li", 0x0200, F_IMM }, { "ai", 0x0220, F_IMM }, { "andi", 0x0240, F_IMM }, { "ori", 0x0260, F_IMM },
    { "ci", 0x0280, F_IMM }, { "lwpi", 0x02E0, F_IMMONLY }, { "limi", 0x0300, F_IMMONLY },
    { "stwp", 0x02A0, F_REG }, { "stst", 0x02C0, F_REG }, { "lst", 0x0080, F_REG }, { "lwp", 0x0090, F_REG },
    { "idle", 0x0340, F_NONE }, { "rset", 0x0360, F_NONE }, { "rtwp", 0x0380, F_NONE },
    { "ckon", 0x03A0, F_NONE }, { "ckof", 0x03C0, F_NONE }, { "lrex", 0x03E0, F_NONE },
    { "rt", 0x045B, F_NONE }, { "nop", 0x1000, F_NONE },
    { NULL, 0, 0 }
};

static void need(int have, int wanted) {
    if (have != wanted) error("%s needs %d operand%s", line->mnemonic, wanted, wanted == 1 ? "" : "s");
}

static void emitGeneral(int code, GENERAL source, GENERAL destination, int two) {
    word(code | (destination.mode << 10) | (destination.reg << 6) | (source.mode << 4) | source.reg);
    if (source.hasWord) word(source.word);
    if (two && destination.hasWord) word(destination.word);
}

static int instruction(const OPCODE *op, int n) {
    GENERAL g, h = { 0, 0, 0, 0 };
    VALUE v;
    int target, displacement;
    switch (op->format) {
        case F_TWO:
            need(n, 2);
            g = general(operands[0]);
            h = general(operands[1]);
            emitGeneral(op->code, g, h, 1);
            break;
        case F_GREG:                                                            // COC A,Rn
            need(n, 2);
            g = general(operands[0]);
            h.reg = registerValue(operands[1], 0);
            emitGeneral(op->code, g, h, 0);
            break;
        case F_XOP:
            need(n, 2);
            g = general(operands[0]);
            h.reg = count(operands[1], 15);
            emitGeneral(op->code, g, h, 0);
            break;
        case F_LDCR:                                                            // (16 is 0.)
            need(n, 2);
            g = general(operands[0]);
            v = evaluate(operands[1]);
            if (!v.undefined && (v.address || v.value > 16)) error("count %s is out of range", operands[1]);
            h.reg = v.value & 15;
            emitGeneral(op->code, g, h, 0);
            break;
        case F_ONE:
            need(n, 1);
            g = general(operands[0]);
            emitGeneral(op->code, g, h, 0);
            break;
        case F_JUMP:
            need(n, 1);
            v = evaluate(operands[0]);
            target = v.value;
            displacement = (short)((target - (lc + 2)) & 0xFFFF);
            if (!v.undefined && (displacement & 1)) error("jump to an odd address");
            displacement /= 2;
            if (!v.undefined && (displacement < -128 || displacement > 127))
                error("jump to >%04X is out of range", target);
            word(op->code | (displacement & 0xFF));
            break;
        case F_CRU:
            need(n, 1);
            v = evaluate(operands[0]);
            displacement = (short)v.value;
            if (!v.undefined && (displacement < -128 || displacement > 127)) error("CRU bit %s is out of range", operands[0]);
            word(op->code | (displacement & 0xFF));
            break;
        case F_SHIFT:
            need(n, 2);
            word(op->code | (count(operands[1], 15) << 4) | registerValue(operands[0], 0));
            break;
        case F_IMM:
            need(n, 2);
            word(op->code | registerValue(operands[0], 0));
            word(immediate(operands[1]));
            break;
        case F_IMMONLY:
            need(n, 1);
            word(op->code);
            word(immediate(operands[0]));
            break;
        case F_REG:
            need(n, 1);
            word(op->code | registerValue(operands[0], 0));
            break;
        case F_NONE:
            word(op->code);
            break;
    }
    return 1;
}

// *******************************************************************************************
//
//                                         Directives
//
// *******************************************************************************************

static void define(const char *name, int value, int address) {                  // A label.
    SYMBOL *s;
    if (*name == '\0') return;
    s = add(&module->symbols, name);
    if (s->pass == pass) {
        error("%s is defined twice (also at %s:%d)", name, s->file, s->number);
        return;
    }
    if (s->value != (value & 0xFFFF) || s->address != address || s->pass == 0) changed = 1;
    s->value = value & 0xFFFF;
    s->address = address;
    s->pass = pass;
    s->file = line->file;
    s->number = line->number;
}

static void label(void) {
    define(line->label, lc, !absolute);
}

static void text(const char *operand) {                                         // TEXT ['-]'...'
    int negate = 0, last;
    const char *p = operand;
    if (*p == '-') { negate = 1; p++; }
    if (*p != '\'') { error("TEXT needs a string"); return; }
    p++;
    for (;;) {
        if (*p == '\0') { error("TEXT string not ended"); return; }
        if (*p == '\'') {
            if (p[1] != '\'') break;
            p++;
        }
        last = (unsigned char)*p++;
        if (negate && p[0] == '\'' && p[1] != '\'') last = (-last) & 0xFF;
        put(last);
    }
}

static int directive(int n) {
    const char *m = line->mnemonic;
    VALUE v;
    int i;
    if (strcmp(m, "equ") == 0) {
        need(n, 1);
        if (*line->label == '\0') { error("EQU needs a label"); return 1; }
        v = evaluate(operands[0]);
        if (v.undefined) changed = 1;
        define(line->label, v.value, v.address);
        return 1;
    }
    if (strcmp(m, "data") == 0) {
        even();
        label();
        for (i = 0; i < n; i++) word(evaluate(operands[i]).value);
        return 1;
    }
    if (strcmp(m, "byte") == 0) {
        label();
        for (i = 0; i < n; i++) {
            v = evaluate(operands[i]);
            if (!v.undefined && ((short)v.value < -128 || (short)v.value > 255))
                error("byte %s is out of range", operands[i]);
            put(v.value);
        }
        return 1;
    }
    if (strcmp(m, "text") == 0) {
        label();
        for (i = 0; i < n; i++) text(operands[i]);
        return 1;
    }
    if (strcmp(m, "bss") == 0 || strcmp(m, "bes") == 0) {
        need(n, 1);
        v = evaluate(operands[0]);
        if (v.undefined) changed = 1;
        if (m[1] == 's') label();
        skip(v.value);
        if (m[1] == 'e') label();
        return 1;
    }
    if (strcmp(m, "even") == 0) {
        even();
        label();
        return 1;
    }
    if (strcmp(m, "aorg") == 0) {                                               // Absolute.
        need(n, 1);
        if (!absolute) savedLc = lc;
        v = evaluate(operands[0]);
        if (v.undefined) changed = 1;
        lc = v.value;
        absolute = 1;
        label();
        return 1;
    }
    if (strcmp(m, "rorg") == 0) {                                               // Relocatable : from
        if (n > 0) {                                                            // the module's start.
            v = evaluate(operands[0]);
            if (v.undefined) changed = 1;
            lc = moduleBase + v.value;
        } else if (absolute) lc = savedLc;
        absolute = 0;
        label();
        return 1;
    }
    if (strcmp(m, "unl") == 0) { listOff = 1; return 1; }
    if (strcmp(m, "list") == 0) { listOff = 0; return 1; }
    if (strcmp(m, "idt") == 0 || strcmp(m, "titl") == 0 || strcmp(m, "page") == 0 ||
        strcmp(m, "def") == 0 || strcmp(m, "ref") == 0 || strcmp(m, "sref") == 0 ||
        strcmp(m, "dxop") == 0 || strcmp(m, "copy") == 0 || strcmp(m, "end") == 0) {
        label();
        return 1;
    }
    return 0;
}


// *******************************************************************************************
//
//                                            GPL
//
// *******************************************************************************************
//
//      TI's GPL assembler's language, as the 99/8 source has it : operands source first
//      (ST 9,@FAC), @x CPU RAM (an offset from >8300), *x CPU indirect, RAM(x) VDP RAM (RAM(@x)
//      indirect), VDP(n) a VDP register, ROM(x) GROM, n(i) indexed by the byte at i ; the
//      structured $IF / $ELSE / $SELSE / $END / $SEND, $WHILE, $REPEAT / $UNTIL, MOVE n FROM
//      a TO b, FMT blocks, DATA (bytes ; #x a word, :text: its characters).
//

enum { G_CPU, G_VDP, G_VREG, G_GROM, G_IMMEDIATE };

typedef struct _gas {
    int kind, value, indirect, hasIndex, index, undefined;
} GAS;

static int gromBase;                                                            // GROM n : n * >2000.
static int vdpBase[7] = { 0x000, 0x800, 0x380, 0x400, 0x800, 0x780, 0x000 };    // BASE
static int structured;                                                          // Ids for the labels
                                                                                // of $IF ...
typedef struct _block {
    int kind, id, hasElse;
} BLOCK;

enum { B_IF, B_WHILE, B_REPEAT };
static BLOCK blocks[64];
static int blockDepth;

static void trim(char *s) {
    char *p = s;
    int n;
    while (*p == ' ' || *p == '\t') p++;
    memmove(s, p, strlen(p) + 1);
    n = strlen(s);
    while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t')) s[--n] = '\0';
}

static int gplList(const char *text, char list[][256]) {                        // Split at commas
    int count = 0, depth = 0, quoted = 0, n = 0;                                // outside 'strings',
    const char *p;                                                              // :strings: and
    if (*text == '\0') return 0;                                                // brackets.
    for (p = text;; p++) {
        int k;
        if (*p == '\0' || (*p == ',' && !quoted && depth == 0)) {
            if (count < MAXOPERANDS) { list[count][n] = '\0'; trim(list[count]); count++; }
            n = 0;
            if (*p == '\0') break;
            continue;
        }
        if (!quoted && (k = gplString(p, text)) > 0) {
            while (k-- > 0) { if (n < 255) list[count][n++] = *p; p++; }
            p--;
            continue;
        }
        if (*p == '\'') quoted = !quoted;
        if (!quoted && *p == '(') depth++;
        if (!quoted && *p == ')') depth--;
        if (count < MAXOPERANDS && n < 255) list[count][n++] = *p;
    }
    return count;
}

static int startsWith(const char *s, const char *prefix) {
    return strncmp(s, prefix, strlen(prefix)) == 0;
}

static int inside(const char *text, const char *name, char *out) {             // name(x) : x.
    int n = strlen(name), length = strlen(text);
    if (strncmp(text, name, n) != 0 || text[n] != '(' || text[length - 1] != ')') return 0;
    memcpy(out, text + n + 1, length - n - 2);
    out[length - n - 2] = '\0';
    return 1;
}

static void address(GAS *g, const char *text) {                                // x, or x(i).
    char before[256], index[256];
    VALUE v;
    if (indexed(text, before, index)) {
        v = evaluate(before);
        g->hasIndex = 1;
        g->index = evaluate(index).value;
    } else v = evaluate(text);
    g->value = v.value;
    g->undefined = v.undefined;
}

static GAS gas(const char *text) {                                             // An operand.
    GAS g = { G_IMMEDIATE, 0, 0, 0, 0, 0 };
    char in[256];
    static const char *bases[] = { "screen", "char", "table", "sprite", "sprpat", "motion", "other" };
    static const int sizes[] = { 1, 8, 1, 4, 8, 4, 1 };
    int i;
    if (text[0] == '@') { g.kind = G_CPU; address(&g, text + 1); return g; }
    if (text[0] == '*') { g.kind = G_CPU; g.indirect = 1; address(&g, text + 1); return g; }
    if (inside(text, "ram", in)) {
        g.kind = G_VDP;
        if (in[0] == '@') { g.indirect = 1; address(&g, in + 1); }
        else address(&g, in);
        return g;
    }
    if (inside(text, "vdp", in)) { g.kind = G_VREG; address(&g, in); return g; }
    if (inside(text, "rom", in) || inside(text, "grom", in)) {
        g.kind = G_GROM;
        if (in[0] == '@') { g.hasIndex = 1; g.index = evaluate(in + 1).value; g.value = 0; }
        else address(&g, in);
        return g;
    }
    for (i = 0; i < 7; i++)
        if (inside(text, bases[i], in)) {
            VALUE v = evaluate(in);
            g.kind = G_VDP;
            g.value = (vdpBase[i] + v.value * sizes[i]) & 0xFFFF;
            g.undefined = v.undefined;
            return g;
        }
    if (strcmp(text, "cb") == 0) { g.kind = G_CPU; g.value = 0x7D; return g; }
    if (strcmp(text, "ypt") == 0) { g.kind = G_CPU; g.value = 0x7E; return g; }
    if (strcmp(text, "xpt") == 0) { g.kind = G_CPU; g.value = 0x7F; return g; }
    {
        VALUE v = evaluate(text);
        g.value = v.value;
        g.undefined = v.undefined;
    }
    return g;
}

static void putGas(GAS g) {                                                     // Its bytes.
    int v = g.value & 0xFFFF, b;
    if (g.kind == G_VREG) { put(v); return; }
    if (g.kind == G_IMMEDIATE || g.kind == G_GROM) { error("not a CPU or VDP address"); return; }
    if (g.kind == G_CPU && !g.indirect && !g.hasIndex && v < 0x80) { put(v); return; }
    b = 0x80 | (g.hasIndex ? 0x40 : 0) | (g.kind == G_VDP ? 0x20 : 0) | (g.indirect ? 0x10 : 0);
    if (v < 0x0F00) {
        put(b | (v >> 8));
        put(v);
    } else {
        put(b | 0x0F);
        put(v >> 8);
        put(v);
    }
    if (g.hasIndex) put(g.index);
}

static void putImmediate(GAS g, int two) {
    if (two) word(g.value);
    else put(g.value);                                                          // (The low byte, as
                                                                                // TI's did : RSTK+2.)
}

static void gplTarget(int code, int target) {                                   // BR / BS : in this
    if (((target ^ lc) & 0xE000) != 0) error("branch to >%04X is outside this GROM", target & 0xFFFF);
    put(code | ((target >> 8) & 0x1F));                                         // GROM.
    put(target);
}

static void twoOperand(int code, int d, GAS source, GAS destination) {
    int immediate = source.kind == G_IMMEDIATE;
    put(code | (immediate ? 2 : 0) | d);
    putGas(destination);
    if (immediate) putImmediate(source, d);
    else putGas(source);
}

static const char *generated(int kind, int id) {                                // Labels for $IF ...
    static char name[4][32];
    static int k;
    k = (k + 1) & 3;
    snprintf(name[k], sizeof(name[k]), "\001%c%d", kind, id);
    return name[k];
}

static int labelValue(const char *name) {
    SYMBOL *s = find(&module->symbols, name);
    if (s == NULL || s->pass == 0) { changed = 1; return lc; }
    return s->value;
}

static void defineHere(const char *name) {
    define(name, lc, 1);
}

typedef struct _comparison {
    const char *name;
    int code, d, sense;                                                         // sense : 1 if the
} COMPARISON;                                                                   // bit set is true.

static const COMPARISON comparisons[] = {
    { ".eq.", 0xD4, 0, 1 }, { ".ne.", 0xD4, 0, 0 }, { ".h.", 0xC4, 0, 1 }, { ".he.", 0xC8, 0, 1 },
    { ".l.", 0xC8, 0, 0 }, { ".le.", 0xCC, 0, 0 }, { ".gt.", 0xCC, 0, 1 }, { ".ge.", 0xD0, 0, 1 },
    { ".lt.", 0xD0, 0, 0 },
    { ".deq.", 0xD4, 1, 1 }, { ".dne.", 0xD4, 1, 0 }, { ".dh.", 0xC4, 1, 1 }, { ".dhe.", 0xC8, 1, 1 },
    { ".dl.", 0xC8, 1, 0 }, { ".dle.", 0xCC, 1, 0 }, { ".dgt.", 0xCC, 1, 1 }, { ".dge.", 0xD0, 1, 1 },
    { ".dlt.", 0xD0, 1, 0 },
    { NULL, 0, 0, 0 }
};

static int words(const char *text, char list[][256]) {                         // Split at spaces
    int count = 0, n = 0, quoted = 0;                                           // outside strings.
    const char *p;
    for (p = text;; p++) {
        int k;
        if (*p == '\0' || ((*p == ' ' || *p == '\t') && !quoted)) {
            if (n > 0 && count < MAXOPERANDS) { list[count][n] = '\0'; count++; }
            n = 0;
            if (*p == '\0') break;
            continue;
        }
        if (!quoted && (k = gplString(p, text)) > 0) {
            while (k-- > 0) { if (n < 255) list[count][n++] = *p; p++; }
            p--;
            continue;
        }
        if (*p == '\'') quoted = !quoted;
        if (n < 255) list[count][n++] = *p;
    }
    return count;
}

static char conditionWords[MAXOPERANDS][256];

static int condition(int *count, int *after) {                                  // The test : 1 if
    char (*w)[256] = conditionWords;                                            // the bit set means
    int i = 0, not = 0, mask = -1, sense = 1;                                   // it is true.
    const COMPARISON *c;
    if (startsWith(w[i], ".not.")) { not = 1; i++; }
    if (strcmp(w[i], ".carry.") == 0 || strcmp(w[i], ".ovf.") == 0 || strcmp(w[i], ".h.") == 0 ||
        strcmp(w[i], ".gt.") == 0) {
        put(w[i][1] == 'c' ? 0x0C : w[i][1] == 'o' ? 0x0D : w[i][1] == 'h' ? 0x09 : 0x0A);
        *after = i + 1;
        return !not;
    }
    if (startsWith(w[i], ".bit")) {                                             // .BITn / .BIT(n)
        char *p = w[i] + 4;
        VALUE v;
        if (*p == '(') {
            char in[256];
            snprintf(in, sizeof(in), "%s", p + 1);
            if (strlen(in) > 0) in[strlen(in) - 1] = '\0';
            v = evaluate(in);
        } else v = evaluate(p);
        mask = 1 << (v.value & 7);                                            // (Bit 0 : the LSB.)
        i++;
    }
    if (i + 2 >= *count) { error("bad condition"); *after = *count; return 1; }
    {
        GAS a = gas(w[i]), b;
        int k = i + 1;
        if (strcmp(w[k], ".not.") == 0) { not = !not; k++; }
        for (c = comparisons; c->name != NULL && strcmp(c->name, w[k]) != 0; c++) {}
        if (c->name == NULL && w[k][0] == '.') {                                // .EQ.1 : the operand
            char *dot = strchr(w[k] + 1, '.');                                  // joined on.
            if (dot != NULL && dot[1] != '\0' && *count < MAXOPERANDS) {
                int j;
                for (j = *count; j > k + 1; j--) strcpy(w[j], w[j - 1]);
                strcpy(w[k + 1], dot + 1);
                dot[1] = '\0';
                (*count)++;
                for (c = comparisons; c->name != NULL && strcmp(c->name, w[k]) != 0; c++) {}
            }
        }
        if (c->name == NULL) { error("unknown comparison %s", w[k]); *after = *count; return 1; }
        b = gas(w[k + 1]);
        *after = k + 2;
        if (mask >= 0) {                                                        // CLOG mask : the
            GAS m = { G_IMMEDIATE, mask, 0, 0, 0, 0 };                          // bit set if it is 0.
            int one = (b.value != 0);
            twoOperand(0xD8, 0, m, a);
            sense = (strcmp(c->name, ".eq.") == 0) ? !one : one;
        } else if (c->code == 0xD4 && b.kind == G_IMMEDIATE && !b.undefined && b.value == 0) {
            put(0x8E | c->d);                                                   // = 0 : CZ.
            putGas(a);
            sense = c->sense;
        } else {
            twoOperand(c->code, c->d, b, a);
            sense = c->sense;
        }
    }
    return not ? !sense : sense;
}

static void fmtItems(const char *text);
static void list(int address);

static void fmtItem(char *item) {
    int n = strlen(item);
    char in[256];
    if (n == 0) return;
    if (item[n - 1] == '^' || item[n - 1] == '<') {                             // ROW+ / COL+
        char count[256];
        VALUE v;
        memcpy(count, item, n - 1);
        count[n - 1] = '\0';
        v = evaluate(count);
        if (!v.undefined && (v.value < 1 || v.value > 32)) error("FMT count %s out of range", item);
        put((item[n - 1] == '^' ? 0xA0 : 0x80) + ((v.value - 1) & 0x1F));
        return;
    }
    if (item[0] == '\'') {                                                      // '...'
        memcpy(in, item + 1, n - 2);
        in[n - 2] = '\0';
        if (in[0] == ':' && strlen(in) > 1 && in[strlen(in) - 1] == ':') {      // ':text:'
            int k, length = strlen(in) - 2;
            for (k = 0; k < length; k += 32) {
                int part = length - k > 32 ? 32 : length - k, j;
                put(part - 1);
                for (j = 0; j < part; j++) put((unsigned char)in[1 + k + j]);
            }
        } else if (in[0] == '@' || in[0] == '*' || strncasecmp(in, "ram(", 4) == 0) {    // From
            char *q;                                                            // memory.
            for (q = in; *q; q++) *q = tolower((unsigned char)*q);
            put(0xE0);
            putGas(gas(in));
        } else {                                                                // '1,2,3' : codes.
            char list[MAXOPERANDS][256];
            int count = gplList(in, list), k;
            put(count - 1);
            for (k = 0; k < count; k++) put(evaluate(list[k]).value);
        }
        return;
    }
    {
        char *bracket = strchr(item, '(');                                      // n(...) : FOR.
        if (bracket != NULL && item[n - 1] == ')') {
            char count[256];
            int start;
            VALUE v;
            memcpy(count, item, bracket - item);
            count[bracket - item] = '\0';
            v = evaluate(count);
            put(0xC0 + ((v.value - 1) & 0x1F));
            start = lc;                                                         // (FEND : back to the
                                                                                // byte after FOR.)
            memcpy(in, bracket + 1, n - (bracket - item) - 2);
            in[n - (bracket - item) - 2] = '\0';
            fmtItems(in);
            put(0xFB);
            word(start);
            return;
        }
    }
    error("unknown FMT item %s", item);
}

static void fmtItems(const char *text) {
    char list[MAXOPERANDS][256];
    int count = gplList(text, list), k;
    for (k = 0; k < count; k++) fmtItem(list[k]);
}

static void gplData(const char *text) {
    char list[MAXOPERANDS][256];
    int count = gplList(text, list), k;
    for (k = 0; k < count; k++) {
        char *item = list[k];
        int n = gplString(item, item);
        if (item[0] == '#') word(evaluate(item + 1).value);
        else if (n > 0 && n == (int)strlen(item)) {                             // :text:
            int j;
            for (j = 1; j < n - 1; j++) {
                if (item[j] == ':') j++;
                put((unsigned char)item[j]);
            }
        } else {
            VALUE v = evaluate(item);
            if (!v.undefined && ((short)v.value < -128 || (short)v.value > 255)) error("byte %s is out of range", item);
            put(v.value);
        }
    }
}

static void move(const char *text) {                                            // MOVE n FROM a TO b
    const char *from = strstr(text, " from "), *to = strstr(text, " to ");
    char count[256], source[256], destination[256];
    GAS n, s, d;
    int code = 0x20;
    if (from == NULL || to == NULL || to < from) { error("MOVE needs n FROM a TO b"); return; }
    snprintf(count, sizeof(count), "%.*s", (int)(from - text), text);
    snprintf(source, sizeof(source), "%.*s", (int)(to - from - 6), from + 6);
    snprintf(destination, sizeof(destination), "%s", to + 4);
    trim(count); trim(source); trim(destination);
    n = gas(count);
    s = gas(source);
    d = gas(destination);
    if (n.kind == G_IMMEDIATE) code |= 0x01;
    if (d.kind != G_GROM) code |= 0x10;
    if (d.kind == G_VREG) code |= 0x08;
    if (s.kind == G_CPU || s.kind == G_VDP) code |= 0x04;
    if (s.kind == G_GROM && s.hasIndex) code |= 0x02;
    if (s.kind == G_IMMEDIATE || s.kind == G_VREG) error("MOVE from %s", source);
    put(code);
    if (n.kind == G_IMMEDIATE) word(n.value); else putGas(n);
    if (d.kind == G_GROM) word(d.value); else putGas(d);
    if (s.kind == G_GROM) {
        word(s.value);
        if (s.hasIndex) put(s.index);
    } else putGas(s);
}

typedef struct _gplop {
    const char *name;
    int code, format;
} GPLOP;

enum { P_TWO, P_SHIFT, P_ONE, P_BRANCH, P_LONG, P_NONE, P_BYTE, P_OPTIONAL };

static const GPLOP gplops[] = {
    { "add", 0xA0, P_TWO }, { "a", 0xA0, P_TWO }, { "sub", 0xA4, P_TWO }, { "s", 0xA4, P_TWO },
    { "mul", 0xA8, P_TWO }, { "div", 0xAC, P_TWO }, { "and", 0xB0, P_TWO }, { "or", 0xB4, P_TWO },
    { "xor", 0xB8, P_TWO }, { "st", 0xBC, P_TWO }, { "ex", 0xC0, P_TWO }, { "ch", 0xC4, P_TWO },
    { "che", 0xC8, P_TWO }, { "cgt", 0xCC, P_TWO }, { "cge", 0xD0, P_TWO }, { "ceq", 0xD4, P_TWO },
    { "clog", 0xD8, P_TWO }, { "sra", 0xDC, P_SHIFT }, { "sll", 0xE0, P_SHIFT }, { "srl", 0xE4, P_SHIFT },
    { "src", 0xE8, P_SHIFT }, { "coinc", 0xEC, P_TWO }, { "i/o", 0xF4, P_SHIFT }, { "swgr", 0xF8, P_TWO },
    { "abs", 0x80, P_ONE }, { "neg", 0x82, P_ONE }, { "inv", 0x84, P_ONE }, { "clr", 0x86, P_ONE },
    { "fetch", 0x88, P_ONE }, { "case", 0x8A, P_ONE }, { "push", 0x8C, P_ONE }, { "cz", 0x8E, P_ONE },
    { "inc", 0x90, P_ONE }, { "dec", 0x92, P_ONE }, { "inct", 0x94, P_ONE }, { "dect", 0x96, P_ONE },
    { "br", 0x40, P_BRANCH }, { "bs", 0x60, P_BRANCH }, { "b", 0x05, P_LONG }, { "call", 0x06, P_LONG },
    { "rtn", 0x00, P_NONE }, { "rtnc", 0x01, P_NONE }, { "rand", 0x02, P_OPTIONAL }, { "scan", 0x03, P_NONE },
    { "back", 0x04, P_BYTE }, { "all", 0x07, P_BYTE }, { "h", 0x09, P_NONE }, { "gt", 0x0A, P_NONE },
    { "exit", 0x0B, P_NONE }, { "carry", 0x0C, P_NONE }, { "ovf", 0x0D, P_NONE }, { "parse", 0x0E, P_BYTE },
    { "xml", 0x0F, P_BYTE }, { "cont", 0x10, P_NONE }, { "exec", 0x11, P_NONE }, { "rtnb", 0x12, P_NONE },
    { "rtgr", 0x13, P_NONE },
    { NULL, 0, 0 }
};

static const GPLOP *gplop(const char *name, int *d) {                           // (D... : a word.)
    const GPLOP *op;
    *d = 0;
    for (op = gplops; op->name != NULL; op++) if (strcmp(op->name, name) == 0) return op;
    if (name[0] == 'd')
        for (op = gplops; op->name != NULL; op++)
            if (strcmp(op->name, name + 1) == 0 && (op->format == P_TWO || op->format == P_SHIFT || op->format == P_ONE)) {
                *d = 1;
                return op;
            }
    return NULL;
}

static void structure(const char *m, const char *operands) {                    // $IF ...
    int count = words(operands, conditionWords), after = 0, sense, id;
    BLOCK *b = blockDepth > 0 ? &blocks[blockDepth - 1] : NULL;
    if (strcmp(m, "$if") == 0 || strcmp(m, "$while") == 0) {
        id = ++structured;
        if (m[1] == 'w') defineHere(generated('t', id));
        sense = condition(&count, &after);
        if (after < count && strcmp(conditionWords[after], "goto") == 0) {      // $IF c GOTO x
            if (after + 1 >= count) { error("GOTO needs a label"); return; }
            gplTarget(sense ? 0x60 : 0x40, evaluate(conditionWords[after + 1]).value);
            return;
        }
        gplTarget(sense ? 0x40 : 0x60, labelValue(generated('e', id)));         // Else past it.
        if (blockDepth == 64) { error("too deep"); return; }
        blocks[blockDepth].kind = m[1] == 'w' ? B_WHILE : B_IF;
        blocks[blockDepth].id = id;
        blocks[blockDepth].hasElse = 0;
        blockDepth++;
        return;
    }
    if (strcmp(m, "$repeat") == 0) {
        id = ++structured;
        defineHere(generated('t', id));
        blocks[blockDepth].kind = B_REPEAT;
        blocks[blockDepth].id = id;
        blockDepth++;
        return;
    }
    if (b == NULL) { error("%s without $IF, $WHILE or $REPEAT", m); return; }
    if (strcmp(m, "$until") == 0) {
        if (b->kind != B_REPEAT) { error("$UNTIL without $REPEAT"); return; }
        sense = condition(&count, &after);
        gplTarget(sense ? 0x40 : 0x60, labelValue(generated('t', b->id)));
        blockDepth--;
        return;
    }
    if (strcmp(m, "$else") == 0 || strcmp(m, "$selse") == 0) {
        if (b->kind != B_IF || b->hasElse) { error("%s without $IF", m); return; }
        if (m[1] == 'e') {
            put(0x05);
            word(labelValue(generated('x', b->id)));
        } else gplTarget(0x40, labelValue(generated('x', b->id)));
        defineHere(generated('e', b->id));
        b->hasElse = 1;
        return;
    }
    if (strcmp(m, "$end") == 0 || strcmp(m, "$send") == 0) {
        if (b->kind == B_WHILE) {
            if (m[1] == 'e') {
                put(0x05);
                word(labelValue(generated('t', b->id)));
            } else gplTarget(0x40, labelValue(generated('t', b->id)));
            defineHere(generated('e', b->id));
        } else if (b->kind == B_IF) {
            if (!b->hasElse) defineHere(generated('e', b->id));
            defineHere(generated('x', b->id));
        } else { error("%s for $REPEAT", m); return; }
        blockDepth--;
        return;
    }
    error("unknown %s", m);
}

static void gplLine(void) {
    const char *m = line->mnemonic;
    char ops[MAXOPERANDS][256];
    int n, d;
    const GPLOP *op;
    lineByteCount = lineByteTotal = 0;
    lineStart = lc;
    if (*m == '\0' || strcmp(m, "?copy") == 0) { label(); list(lineStart); return; }
    if (strcmp(m, "equ") == 0) {
        char before[256], remark[256];
        VALUE v;
        if (indexed(line->operands, before, remark)) v = evaluate(before);    // x(>66) : a remark.
        else v = evaluate(line->operands);
        if (v.undefined) changed = 1;
        if (*line->label == '\0') error("EQU needs a label");
        else define(line->label, v.value, v.address);
        list(lineStart);
        return;
    }
    if (strcmp(m, "grom") == 0) {
        gromBase = (evaluate(line->operands).value & 7) * 0x2000;
        lc = gromBase;
        lineStart = lc;
        label(); list(lineStart); return;
    }
    if (strcmp(m, "org") == 0) {
        lc = gromBase + evaluate(line->operands).value;
        lineStart = lc;
        label(); list(lineStart); return;
    }
    label();
    if (strcmp(m, "base") == 0) {
        int k;
        n = gplList(line->operands, ops);
        for (k = 0; k < n && k < 7; k++) vdpBase[k] = evaluate(ops[k]).value;
    } else if (strcmp(m, "data") == 0) gplData(line->operands);
    else if (strcmp(m, "fmt") == 0) { put(0x08); fmtItems(line->operands); put(0xFB); }
    else if (strcmp(m, "move") == 0) move(line->operands);
    else if (strcmp(m, "home") == 0) { put(0x87); put(0x7E); }
    else if (strcmp(m, "pop") == 0) {                                           // POP d : ST *>7C,d,
        GAS from = { G_CPU, 0x7C, 1, 0, 0, 0 };                                 // as the ROM has it.
        twoOperand(0xBC, 0, from, gas(line->operands));
    }
    else if (strcmp(m, "sb") == 0 || strcmp(m, "rb") == 0 || strcmp(m, "tbr") == 0) {    // Bit n of
        GAS mask = { G_IMMEDIATE, 0, 0, 0, 0, 0 };                              // a byte : set,
        n = gplList(line->operands, ops);                                       // reset, test.
        if (n != 2) error("%s needs 2 operands", m);
        else {
            mask.value = 1 << (evaluate(ops[1]).value & 7);
            if (m[0] == 'r') mask.value = ~mask.value & 0xFF;
            twoOperand(m[0] == 's' ? 0xB4 : m[0] == 'r' ? 0xB0 : 0xD8, 0, mask, gas(ops[0]));
        }
    }
    else if (m[0] == '$') structure(m, line->operands);
    else if (strcmp(m, "unl") == 0) listOff = 1;
    else if (strcmp(m, "list") == 0) listOff = 0;
    else if (strcmp(m, "title") == 0 || strcmp(m, "page") == 0 || strcmp(m, "listm") == 0 ||
             strcmp(m, "unlm") == 0 || strcmp(m, "end") == 0 || strcmp(m, "checksum") == 0) {}
    else if ((op = gplop(m, &d)) != NULL) {
        n = gplList(line->operands, ops);
        switch (op->format) {
            case P_TWO:
                if (n != 2) { error("%s needs 2 operands", m); break; }
                twoOperand(op->code, d, gas(ops[0]), gas(ops[1]));
                break;
            case P_SHIFT:                                                       // (SLL @x,n)
                if (n != 2) { error("%s needs 2 operands", m); break; }
                twoOperand(op->code, d, gas(ops[1]), gas(ops[0]));
                break;
            case P_ONE:
                if (n != 1) { error("%s needs 1 operand", m); break; }
                put(op->code | d);
                putGas(gas(ops[0]));
                break;
            case P_BRANCH:
                if (n != 1) { error("%s needs 1 operand", m); break; }
                gplTarget(op->code, evaluate(ops[0] + (ops[0][0] == '@')).value);
                break;
            case P_LONG:
                if (n != 1) { error("%s needs 1 operand", m); break; }
                put(op->code);
                word(evaluate(ops[0] + (ops[0][0] == '@')).value);
                break;
            case P_NONE:
                put(op->code);
                break;
            case P_BYTE:
                if (n != 1) { error("%s needs 1 operand", m); break; }
                put(op->code);
                put(evaluate(ops[0]).value);
                break;
            case P_OPTIONAL:
                put(op->code);
                put(n > 0 ? evaluate(ops[0]).value : 0xFF);
                break;
        }
    } else error("unknown GPL mnemonic %s", m);
    list(lineStart);
}

// *******************************************************************************************
//
//                                          Passes
//
// *******************************************************************************************

static void list(int address) {
    int i;
    char bytes[40] = "";
    if (listing == NULL || listOff) return;
    for (i = 0; i < lineByteCount && i < 6; i++) sprintf(bytes + strlen(bytes), "%02X", lineBytes[i]);
    if (lineByteTotal > 6) strcat(bytes, "+");
    if (lineByteTotal > 0 || *line->label || *line->mnemonic)
        fprintf(listing, "%04X %-13s %5d %s\n", address & 0xFFFF, bytes, line->number, line->text);
    else
        fprintf(listing, "%-18s %5d %s\n", "", line->number, line->text);
}

static void assembleLine(void) {
    const OPCODE *op;
    SYMBOL *x;
    int n;
    lineByteCount = lineByteTotal = 0;
    lineStart = lc;
    if (*line->mnemonic == '\0') {                                              // A label alone, or
        label();                                                                // a comment.
        list(lineStart);
        return;
    }
    n = operandList(line->operands, operands);
    if (!directive(n)) {
        for (op = opcodes; op->name != NULL && strcmp(op->name, line->mnemonic) != 0; op++) {}
        if (op->name != NULL) {
            even();
            label();
            instruction(op, n);
        } else if ((x = find(&module->dxops, line->mnemonic)) != NULL) {        // A DXOP's name :
            OPCODE xop = { "xop", 0x2C00, F_XOP };                              // XOP its operand,n.
            char number[16];
            even();
            label();
            need(n, 1);
            snprintf(number, sizeof(number), "%d", x->value);
            strcpy(operands[1], number);
            instruction(&xop, 2);
        } else {
            label();
            error("unknown mnemonic %s", line->mnemonic);
        }
    }
    list(lineStart);
}

static void runPass(void) {
    int i, k;
    structured = 0;
    lc = delta = 0;
    image = NULL;
    for (i = 0; i < imageCount; i++) {
        if (images[i].data != NULL) {
            memset(images[i].data, 0, images[i].capacity);
            memset(images[i].used, 0, images[i].capacity);
        }
        images[i].high = 0;
    }
    for (i = 0; i < itemCount; i++) {
        ITEM *it = &items[i];
        switch (it->type) {
            case ITEM_OUTPUT:
                image = &images[it->image];
                break;
            case ITEM_FILL:
                break;
            case ITEM_ORIGIN:
                lc = it->value;
                delta = it->offset - it->value;
                break;
            case ITEM_MODULE:
                module = &modules[it->module];
                absolute = 0;
                if ((lc & 1) && !module->gpl) lc++;                             // Modules start on a
                moduleBase = lc;                                                // word.
                listOff = 0;
                if (listing != NULL) fprintf(listing, "\n**** %s\n\n", module->path);
                if (module->gpl) {
                    blockDepth = 0;
                    gromBase = lc & 0xE000;
                }
                for (k = 0; k < module->count; k++) {
                    line = &module->lines[k];
                    if (module->gpl) gplLine(); else assembleLine();
                    if (strcmp(line->mnemonic, "end") == 0) break;
                }
                line = NULL;
                break;
        }
    }
}

static void checkDefinitions(void) {                                            // Each DEF defined.
    int i;
    SYMBOL *d;
    for (i = 0; i < HASHSIZE; i++)
        for (d = definitions.bucket[i]; d != NULL; d = d->next) {
            SYMBOL *s = find(&modules[d->value].symbols, d->name);
            if (s == NULL || s->pass != pass) {
                fprintf(stderr, "%s: error : %s is DEF'd but not defined\n", modules[d->value].path, d->name);
                errors++;
            }
        }
}

static int bySymbol(const void *a, const void *b) {
    return strcmp((*(SYMBOL **)a)->name, (*(SYMBOL **)b)->name);
}

static void writeSymbols(const char *path) {                                    // The DEFs.
    FILE *f = fopen(path, "w");
    SYMBOL *d, **list;
    int i, n = 0;
    if (f == NULL) fatal("cannot write %s", path);
    for (i = 0; i < HASHSIZE; i++) for (d = definitions.bucket[i]; d != NULL; d = d->next) n++;
    list = allocate((n + 1) * sizeof(SYMBOL *));
    n = 0;
    for (i = 0; i < HASHSIZE; i++)
        for (d = definitions.bucket[i]; d != NULL; d = d->next) {
            SYMBOL *s = find(&modules[d->value].symbols, d->name);
            if (s != NULL) list[n++] = s;
        }
    qsort(list, n, sizeof(SYMBOL *), bySymbol);
    for (i = 0; i < n; i++) {
        char name[128];
        int k;
        for (k = 0; list[i]->name[k] && k < 127; k++)
            name[k] = k == 0 ? toupper((unsigned char)list[i]->name[k]) : list[i]->name[k];
        name[k] = '\0';
        fprintf(f, "%-12s equ    >%04X\n", name, list[i]->value);
    }
    fclose(f);
    free(list);
}

static void writeImages(void) {
    int i;
    for (i = 0; i < imageCount; i++) {
        IMAGE *im = &images[i];
        FILE *f = fopen(im->path, "wb");
        int size = im->fill > 0 ? im->fill : im->high, k;
        if (im->crc > 0 && size % im->crc != 0) size += im->crc - size % im->crc;
        if (f == NULL) fatal("cannot write %s", im->path);
        if (im->fill > 0 && im->high > im->fill)
            fprintf(stderr, "as9995 : warning : %s is %d bytes, more than its fill size %d\n", im->path, im->high, im->fill);
        unsigned char *out = allocate(size + 1);
        for (k = 0; k < size; k++)
            out[k] = k < im->high && k < im->capacity && im->used[k] ? im->data[k] : im->fillByte;
        if (im->crc > 0) {                                                      // The last 2 bytes
            int block;                                                          // of each block :
            for (block = 0; block + im->crc <= size; block += im->crc) {        // its CRC-16/CCITT.
                unsigned crc = 0xFFFF;
                for (k = block; k < block + im->crc - 2; k++) {
                    int b;
                    crc ^= out[k] << 8;
                    for (b = 0; b < 8; b++) crc = (crc & 0x8000) ? ((crc << 1) ^ 0x1021) & 0xFFFF : (crc << 1) & 0xFFFF;
                }
                if ((k < im->high && im->used[k]) || (k + 1 < im->high && im->used[k + 1]))
                    fprintf(stderr, "as9995 : warning : %s : the CRC at >%X writes over code\n", im->path, k);
                out[k] = crc >> 8;
                out[k + 1] = crc;
            }
        }
        fwrite(out, 1, size, f);
        free(out);
        fclose(f);
    }
}

// *******************************************************************************************
//
//                                         Command line
//
// *******************************************************************************************

static void usage(void) {
    fprintf(stderr, "as9995 [-l listing] [-s symbols] [-I folder]... item...\n"
                    "   items : -o <output>  -f <size>[,<byte>]  -c <block>  -a <address>[=<offset>]  <source>\n");
    exit(2);
}

static void addItem(ITEM it) {
    items = realloc(items, (itemCount + 1) * sizeof(ITEM));
    if (items == NULL) fatal("out of memory");
    items[itemCount++] = it;
}

int main(int argc, char *argv[]) {
    const char *listName = NULL, *symbolName = NULL;
    int i, current = -1;
    modules = allocate(argc * sizeof(MODULE));
    images = allocate(argc * sizeof(IMAGE));
    for (i = 1; i < argc; i++) {
        ITEM it = { 0, 0, 0, 0, 0 };
        const char *a = argv[i];
        if ((strcmp(a, "-l") == 0 || strcmp(a, "-s") == 0 || strcmp(a, "-I") == 0 || strcmp(a, "-o") == 0 ||
             strcmp(a, "-f") == 0 || strcmp(a, "-a") == 0 || strcmp(a, "-c") == 0) && i + 1 >= argc) usage();
        if (strcmp(a, "-l") == 0) listName = argv[++i];
        else if (strcmp(a, "-s") == 0) symbolName = argv[++i];
        else if (strcmp(a, "-I") == 0) {
            if (includeCount == MAXINCLUDE) fatal("too many -I folders");
            includes[includeCount++] = argv[++i];
        } else if (strcmp(a, "-o") == 0) {
            images[imageCount].path = argv[++i];
            current = imageCount;
            it.type = ITEM_OUTPUT;
            it.image = imageCount++;
            addItem(it);
        } else if (strcmp(a, "-f") == 0) {
            char size[64], *comma;
            snprintf(size, sizeof(size), "%s", argv[++i]);
            if (current < 0) fatal("-f %s before any -o", size);
            images[current].fillByte = 0;
            if ((comma = strchr(size, ',')) != NULL) {
                *comma = '\0';
                if (!number(comma + 1, &images[current].fillByte)) fatal("bad fill byte %s", comma + 1);
            }
            if (!number(size, &images[current].fill) || images[current].fill <= 0) fatal("bad fill size %s", size);
        } else if (strcmp(a, "-c") == 0) {
            if (current < 0) fatal("-c %s before any -o", argv[i + 1]);
            if (!number(argv[++i], &images[current].crc) || images[current].crc < 4) fatal("bad CRC block %s", argv[i]);
        } else if (strcmp(a, "-a") == 0) {
            char where[64], *equals;
            snprintf(where, sizeof(where), "%s", argv[++i]);
            it.type = ITEM_ORIGIN;
            if ((equals = strchr(where, '=')) != NULL) *equals = '\0';
            if (!number(where, &it.value)) fatal("bad address %s", where);
            it.offset = it.value;
            if (equals != NULL && !number(equals + 1, &it.offset)) fatal("bad offset %s", equals + 1);
            addItem(it);
        } else if (a[0] == '-') usage();
        else {
            int k, known = 0;
            char *folder = folderOf(a);
            for (k = 0; k < folderCount; k++) if (strcmp(folders[k], folder) == 0) known = 1;
            if (!known && folderCount < 256) folders[folderCount++] = folder;
            modules[moduleCount].path = a;
            modules[moduleCount].gpl = strlen(a) > 4 && strcasecmp(a + strlen(a) - 4, ".gpl") == 0;
            it.type = ITEM_MODULE;
            it.module = moduleCount++;
            addItem(it);
        }
    }
    if (moduleCount == 0) usage();
    for (i = 0; i < moduleCount; i++) load(&modules[i], modules[i].path, 0);
    prepare();
    for (pass = 1; pass <= MAXPASSES; pass++) {                                 // Until every value
        changed = 0;                                                            // stays the same.
        runPass();
        if (!changed && pass > 1) break;
    }
    if (pass > MAXPASSES) fprintf(stderr, "as9995 : warning : values still changing after %d passes\n", MAXPASSES);
    final = 1;
    pass++;
    if (listName != NULL && (listing = fopen(listName, "w")) == NULL) fatal("cannot write %s", listName);
    runPass();
    if (listing != NULL) fclose(listing);
    checkDefinitions();
    if (errors > 0) {
        fprintf(stderr, "as9995 : %d error%s\n", errors, errors == 1 ? "" : "s");
        return 1;
    }
    writeImages();
    if (symbolName != NULL) writeSymbols(symbolName);
    return 0;
}
