// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      as9995.c
//      Purpose :   TMS9900 / TMS9995 assembler for the TI-99/8 system source, in its
//                  reformatted form (documents/source : lower case mnemonics, PascalCase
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
//      characters, and case does not matter (but in strings).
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
} MODULE;

typedef struct _image {                                                         // An output file.
    const char *path;
    unsigned char *data, *used;
    int capacity, high;                                                         // high : one past
    int fill, fillByte;                                                         // the last byte.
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
static MODULE *module;                                                          // Being assembled.
static LINE *line;
static IMAGE *image;
static int lc, delta, absolute, savedLc, moduleBase;
static FILE *listing;
static int listOff;
static unsigned char lineBytes[16];
static int lineByteCount, lineByteTotal, lineStart;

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
    return isalnum(c) || c == '$' || c == '_' || c == '.' || c == '#' || c == '?' || c == '!';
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

static char *folderOf(const char *path) {
    const char *slash = strrchr(path, '/');
    return slash == NULL ? copyString(".", 1) : copyString(path, slash - path);
}

static char *locate(const char *operand) {                                      // A COPY's file.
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
        snprintf(path, sizeof(path), "%s/%s.asm", folder, name);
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
                strcmp(path + strlen(path) - 4, ".asm") == 0) {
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
        split(l);
        if (strcmp(l->mnemonic, "copy") == 0) {
            char *included = locate(l->operands);
            if (included == NULL) fatal("%s:%d: cannot find COPY %s", path, number, l->operands);
            load(m, included, depth + 1);
        }
    }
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
                if (lc & 1) lc++;                                               // Modules start on a
                moduleBase = lc;                                                // word.
                listOff = 0;
                if (listing != NULL) fprintf(listing, "\n**** %s\n\n", module->path);
                for (k = 0; k < module->count; k++) {
                    line = &module->lines[k];
                    assembleLine();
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
        if (f == NULL) fatal("cannot write %s", im->path);
        if (im->fill > 0 && im->high > im->fill)
            fprintf(stderr, "as9995 : warning : %s is %d bytes, more than its fill size %d\n", im->path, im->high, im->fill);
        for (k = 0; k < size; k++)
            fputc(k < im->high && k < im->capacity && im->used[k] ? im->data[k] : im->fillByte, f);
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
                    "   items : -o <output>  -f <size>[,<byte>]  -a <address>[=<offset>]  <source>\n");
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
             strcmp(a, "-f") == 0 || strcmp(a, "-a") == 0) && i + 1 >= argc) usage();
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
