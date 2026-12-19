// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      control.c
//      Purpose :   Control of the TI-99/8 from the PC, over the serial link (scripts/control.py).
//      Date :      18th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      From old/dai-computer's control part, its protocol kept. A program on the PC
//      (scripts/control.py) sends commands over the serial link : on the board the USB-C
//      port the log uses, on the PC a TCP port (-control). CTLUpdate() does them, between
//      the machine's lines.
//
//      A command is a line of text : a word, then its arguments, separated by spaces. Every
//      number, and every name or data, is in hex (names and data as two digits a byte), so
//      nothing needs quoting. The reply is a line : "OK", perhaps followed by a space and
//      the answer, or "ERR" and a message.
//
//      HELLO                       Start : the log is turned off. OK TI99CONTROL <version>
//      BYE                         End : the log is turned on again (also after 10s silence).
//      STATUS                      OK <paused> <typing> <menu> : each 0 or 1
//      DIR <dir> [start]           OK <entries> : each <D or F>:<size>:<name>, comma separated,
//                                  from entry start (0) : as many as fit, so ask again from the next
//      READ <file> <offset> <n>    OK <data> : up to n bytes (n up to 4096) from offset
//      WRITE <file> <offset> <data>   Write into an existing file (extending it at its end)
//      CREATE <file>               A new empty file (replacing any)
//      DELETE <file>               Delete a file, or an empty directory
//      RENAME <old> <new>
//      MKDIR <dir>
//      PAUSE, RESUME               Stop and start the machine
//      SHOT <file>                 The machine's picture, as a PPM file (640 x 480) on the storage
//      KEY <code>                  Press a key of the keyboard, by its USB code, for 60ms : the
//                                  emulator's own (F7, F10) and its menus' too
//      TYPE <text>                 Type it (up to 1024 characters, as -type : $0A ENTER, "\p" a
//                                  second's pause ; STATUS says when it is done)
//      SCREEN                      OK <text> : the screen's text, 24 lines each ending with $0A
//      REGS                        OK <pc> <wp> <st> <r0> ... <r15> <crus>
//      SETREG <reg> <value>        PC, WP, ST, R0-R15 (the registers in the workspace)
//      PEEK <address> <n>          OK <data> : up to 4096 bytes, logical, as the CPU sees them
//                                  (without side effects)
//      POKE <address> <data>       Logical, as the CPU writes
//      PPEEK <address> <n>         Physical (24 bit) : plain memory only, else $FF
//      PPOKE <address> <data>      Physical : RAM only
//      RESET                       Reset the machine (a cartridge stays in)
//      SOUND                       OK <f0> <f1> <f2> <v0> <v1> <v2> <vn> : each tone in Hz, and
//                                  the four attenuations, 0 loudest - 15 off
//      CART                        OK <title> : the cartridge in ("" none)
//      CART <file>                 Put a .ti8 in (from the storage) and reset
//      EJECT                       Take the cartridge out and reset
//

#include <string.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include "machine.h"

#define VERSION         (1)
#define MAX_DATA        (4096)                                                      // Bytes a command or reply carries
#define LINE_SIZE       (MAX_DATA * 2 + 512)
#define TIMEOUT_MS      (10000)                                                     // Silence : the log comes back.
#define TIME_SLICE_MS   (20)                                                        // Longest CTLUpdate() runs for

static char command[LINE_SIZE];                                                     // The line coming in
static int commandLength = 0;
static char reply[LINE_SIZE];                                                       // The line going out
static uint8_t data[MAX_DATA];
static bool connected = false,paused = false;
static uint32_t lastCommand;

// *******************************************************************************************
//
//                                      Arguments
//
// *******************************************************************************************

static char *arguments[4];
static int argumentCount;

static int _Digit(char c) {
    c = toupper(c);
    return (c >= '0' && c <= '9') ? c - '0' : (c >= 'A' && c <= 'F') ? c - 'A' + 10 : -1;
}

//
//      An argument as a number.
//
static bool _Number(int n,uint32_t *value) {
    if (n >= argumentCount || *arguments[n] == '\0') return false;
    *value = 0;
    for (char *p = arguments[n];*p != '\0';p++) {
        int d = _Digit(*p);
        if (d < 0) return false;
        *value = (*value << 4) | d;
    }
    return true;
}

//
//      An argument as bytes (two digits each), into a buffer : returns the count, -1 if bad.
//
static int _Bytes(int n,uint8_t *buffer,int size) {
    if (n >= argumentCount) return -1;
    char *p = arguments[n];
    int count = 0;
    while (p[0] != '\0') {
        int h = _Digit(p[0]),l = (p[1] != '\0') ? _Digit(p[1]) : -1;
        if (h < 0 || l < 0 || count >= size) return -1;
        buffer[count++] = (h << 4) | l;
        p += 2;
    }
    return count;
}

//
//      An argument as a name (bytes, ended with a zero).
//
static bool _Name(int n,char *name) {
    int count = _Bytes(n,(uint8_t *)name,FS_MAXFILENAMESIZE);
    if (count < 0) return false;
    name[count] = '\0';
    return true;
}

// *******************************************************************************************
//
//                                      Replies
//
// *******************************************************************************************

static void _Reply(const char *text) {
    strcpy(reply,text);
}

static void _AddHex(const uint8_t *bytes,int count) {
    static const char hex[] = "0123456789ABCDEF";
    char *p = reply + strlen(reply);
    for (int i = 0;i < count && p - reply < LINE_SIZE - 4;i++) {
        *p++ = hex[bytes[i] >> 4];*p++ = hex[bytes[i] & 15];
    }
    *p = '\0';
}

static void _AddText(const char *format,uint32_t value) {
    int n = strlen(reply);
    snprintf(reply + n,LINE_SIZE - n,format,(unsigned)value);
}

static void _Error(const char *message,int32_t code) {
    snprintf(reply,LINE_SIZE,"ERR %s (%d)",message,(int)code);
}

// *******************************************************************************************
//
//                                      File commands
//
// *******************************************************************************************

static void _Dir(void) {
    char name[FS_MAXFILENAMESIZE+1];
    uint32_t start = 0,index = 0;
    if (!_Name(1,name)) { _Error("name",0);return; }
    if (argumentCount > 2 && !_Number(2,&start)) { _Error("start",0);return; }
    int32_t h = FSOpenDirectory(name[0] == '\0' ? "/" : name);
    if (h < 0) { _Error("directory",h);return; }
    _Reply("OK ");
    FSOBJECTINFO info;
    bool first = true;
    int32_t e;
    while ((e = FSReadDirectory(h,&info)) == 0 || e == FSERR_BADNAME) {
        if (e != 0) continue;                                                       // (Too long a name.)
        if (index++ < start) continue;                                              // (Before the start.)
        if (strlen(reply) + strlen(info.name) * 2 + 16 >= LINE_SIZE) break;
        if (!first) strcat(reply,",");
        first = false;
        _AddText(info.isDirectory ? "D:%X:" : "F:%X:",info.size);
        _AddHex((uint8_t *)info.name,strlen(info.name));
    }
    FSCloseDirectory(h);
}

static void _Read(void) {
    char name[FS_MAXFILENAMESIZE+1];
    uint32_t offset,count;
    if (!_Name(1,name) || !_Number(2,&offset) || !_Number(3,&count) || count > MAX_DATA) { _Error("arguments",0);return; }
    int32_t h = FSOpen(name);
    if (h < 0) { _Error("open",h);return; }
    int32_t got = FSSeek(h,offset);
    if (got >= 0) got = FSRead(h,data,count);
    FSClose(h);
    if (got < 0 && got != FSERR_EOF) { _Error("read",got);return; }
    _Reply("OK ");
    _AddHex(data,got < 0 ? 0 : got);
}

static void _Write(void) {
    char name[FS_MAXFILENAMESIZE+1];
    uint32_t offset;
    int count = _Bytes(3,data,MAX_DATA);
    if (!_Name(1,name) || !_Number(2,&offset) || count < 0) { _Error("arguments",0);return; }
    int32_t h = FSOpen(name);
    if (h < 0) { _Error("open",h);return; }
    int32_t done = FSSeek(h,offset);
    if (done >= 0) done = FSWrite(h,data,count);
    int32_t closed = FSClose(h);
    if (done != count) { _Error("write",done);return; }
    if (closed < 0) { _Error("close",closed);return; }
    _Reply("OK");
}

static void _NameCommand(int32_t (*action)(char *),const char *what) {
    char name[FS_MAXFILENAMESIZE+1];
    if (!_Name(1,name)) { _Error("name",0);return; }
    int32_t e = action(name);
    if (e < 0) _Error(what,e); else _Reply("OK");
}

static int32_t _DeleteAny(char *name) {                                             // A file, or an empty directory
    int32_t h = FSOpenDirectory(name);
    if (h >= 0) {                                                                   // It is a directory.
        FSCloseDirectory(h);
        return FSDeleteDirectory(name);
    }
    return FSDelete(name);
}

static void _Rename(void) {
    char from[FS_MAXFILENAMESIZE+1],to[FS_MAXFILENAMESIZE+1];
    if (!_Name(1,from) || !_Name(2,to)) { _Error("names",0);return; }
    int32_t e = FSRename(from,to);
    if (e < 0) _Error("rename",e); else _Reply("OK");
}

// *******************************************************************************************
//
//                                      The picture
//
// *******************************************************************************************

//
//      The machine's picture (as the VDP makes it, without the menu), as a PPM file : P6,
//      then the pixels red, green, blue.
//
static void _Shot(void) {
    char name[FS_MAXFILENAMESIZE+1];
    static uint8_t indices[OUT_VIDEO_WIDTH],row[OUT_VIDEO_WIDTH * 3];
    if (!_Name(1,name)) { _Error("arguments",0);return; }
    const OUTVIDEOSOURCE *v = VIDVideoSource();
    int32_t e = FSCreate(name);
    int32_t h = (e < 0) ? e : FSOpen(name);
    if (h < 0) { _Error("create",h);return; }
    char header[32];
    snprintf(header,sizeof(header),"P6\n%d %d\n255\n",OUT_VIDEO_WIDTH,OUT_VIDEO_HEIGHT);
    e = FSWrite(h,header,strlen(header));
    for (int y = 0;y < OUT_VIDEO_HEIGHT && e >= 0;y++) {
        v->renderLine(y,indices);
        for (int x = 0;x < OUT_VIDEO_WIDTH;x++) {
            uint16_t c = v->getPalette(indices[x]);                                 // $0RGB
            row[x*3] = ((c >> 8) & 15) * 17;row[x*3+1] = ((c >> 4) & 15) * 17;row[x*3+2] = (c & 15) * 17;
        }
        e = FSWrite(h,row,sizeof(row));
    }
    FSClose(h);
    if (e < 0) _Error("write",e); else _Reply("OK");
}

// *******************************************************************************************
//
//                                      The machine's commands
//
// *******************************************************************************************

static void _Type(void) {
    int count = _Bytes(1,data,MAX_DATA - 1);
    if (count < 0) { _Error("text",0);return; }
    data[count] = '\0';
    if (!MACHType((const char *)data)) { _Error("still typing, or too long",0);return; }
    _Reply("OK");
}

static void _Screen(void) {
    char text[48];
    _Reply("OK ");
    for (int i = 0;i < 24;i++) {
        int n = VIDScreenText(i,text);
        while (n > 0 && text[n-1] == ' ') n--;
        text[n++] = '\n';
        _AddHex((const uint8_t *)text,n);
    }
}

static void _Registers(void) {
    _Reply("OK");
    _AddText(" %04X",tms9995.pc);_AddText(" %04X",tms9995.wp);_AddText(" %04X",tms9995.st);
    for (int r = 0;r < 16;r++) {
        uint16_t a = (uint16_t)(tms9995.wp + r * 2);
        _AddText(" %04X",(MEMPeek(a) << 8) | MEMPeek((uint16_t)(a + 1)));
    }
    _AddText(" %d",mem.crus ? 1 : 0);
}

static void _SetRegister(void) {
    uint32_t value;
    if (argumentCount < 3 || !_Number(2,&value)) { _Error("arguments",0);return; }
    char *r = arguments[1];
    for (char *p = r;*p != '\0';p++) *p = toupper(*p);
    value &= 0xFFFF;
    if (strcmp(r,"PC") == 0) tms9995.pc = value & 0xFFFE;
    else if (strcmp(r,"WP") == 0) tms9995.wp = value & 0xFFFE;
    else if (strcmp(r,"ST") == 0) tms9995.st = value;
    else if (r[0] == 'R' && atoi(r + 1) >= 0 && atoi(r + 1) <= 15 && isdigit((unsigned char)r[1])) {
        uint16_t a = (uint16_t)(tms9995.wp + atoi(r + 1) * 2);
        MEMWrite(a,value >> 8);MEMWrite((uint16_t)(a + 1),value & 0xFF);
    }
    else { _Error("register",0);return; }
    _Reply("OK");
}

static void _Sound(void) {
    _Reply("OK");
    for (int i = 0;i < 3;i++) {
        uint16_t divider = SN76GetTone(i);
        _AddText(" %u",divider == 0 ? 0 : (uint32_t)(3579545 / 32 / divider));
    }
    for (int i = 0;i < 4;i++) _AddText(" %u",SN76GetVolume(i));
}

static void _Peek(bool physical) {
    uint32_t address,count;
    if (!_Number(1,&address) || !_Number(2,&count) || count > MAX_DATA) { _Error("arguments",0);return; }
    for (uint32_t i = 0;i < count;i++)
        data[i] = physical ? MEMPhysicalPeek((address + i) & 0xFFFFFF) : MEMPeek((address + i) & 0xFFFF);
    _Reply("OK ");
    _AddHex(data,count);
}

static void _Poke(bool physical) {
    uint32_t address;
    int count = _Bytes(2,data,MAX_DATA);
    if (!_Number(1,&address) || count < 0) { _Error("arguments",0);return; }
    for (int i = 0;i < count;i++) {
        if (physical) MEMPhysicalPoke((address + i) & 0xFFFFFF,data[i]);
        else MEMWrite((address + i) & 0xFFFF,data[i]);
    }
    _Reply("OK");
}

static void _Cartridge(void) {
    char name[FS_MAXFILENAMESIZE+1];
    if (argumentCount >= 2) {
        if (!_Name(1,name)) { _Error("name",0);return; }
        const char *error = CARTLoad(name);
        MACHReset();
        if (error != NULL) { snprintf(reply,LINE_SIZE,"ERR %s",error);return; }
    }
    _Reply("OK ");
    _AddHex((const uint8_t *)CARTTitle(),strlen(CARTTitle()));
}

static void _Key(void) {
    uint32_t code;
    if (!_Number(1,&code) || code < 4 || code > 255) { _Error("key",0);return; }    // (0-3 : none, errors.)
    KBDPressUSBKey(code);
    _Reply("OK");
}

// *******************************************************************************************
//
//                                      Commands
//
// *******************************************************************************************

static void _Execute(void) {
    argumentCount = 0;                                                              // Split into words.
    char *p = command;
    while (*p != '\0' && argumentCount < 4) {
        while (*p == ' ') p++;
        if (*p == '\0') break;
        arguments[argumentCount++] = p;
        while (*p != ' ' && *p != '\0') p++;
        if (*p == ' ') *p++ = '\0';
    }
    if (argumentCount == 0) return;                                                 // (Blank : no reply.)
    char *word = arguments[0];
    for (char *q = word;*q != '\0';q++) *q = toupper(*q);
    if (strcmp(word,"HELLO") == 0) {
        connected = true;COMSetLogging(false);
        snprintf(reply,LINE_SIZE,"OK TI99CONTROL %d",VERSION);
    } else if (!connected) {                                                        // Anything else first : ignored.
        return;
    } else if (strcmp(word,"BYE") == 0) { _Reply("OK"); }
    else if (strcmp(word,"STATUS") == 0) {
        _Reply("OK");_AddText(" %d",paused);_AddText(" %d",MACHIsTyping());_AddText(" %d",MENUIsUp());
    }
    else if (strcmp(word,"DIR") == 0) _Dir();
    else if (strcmp(word,"READ") == 0) _Read();
    else if (strcmp(word,"WRITE") == 0) _Write();
    else if (strcmp(word,"CREATE") == 0) _NameCommand(FSCreate,"create");
    else if (strcmp(word,"DELETE") == 0) _NameCommand(_DeleteAny,"delete");
    else if (strcmp(word,"MKDIR") == 0) _NameCommand(FSCreateDirectory,"mkdir");
    else if (strcmp(word,"RENAME") == 0) _Rename();
    else if (strcmp(word,"SHOT") == 0) _Shot();
    else if (strcmp(word,"KEY") == 0) _Key();
    else if (strcmp(word,"TYPE") == 0) _Type();
    else if (strcmp(word,"SCREEN") == 0) _Screen();
    else if (strcmp(word,"REGS") == 0) _Registers();
    else if (strcmp(word,"SETREG") == 0) _SetRegister();
    else if (strcmp(word,"PEEK") == 0) _Peek(false);
    else if (strcmp(word,"POKE") == 0) _Poke(false);
    else if (strcmp(word,"PPEEK") == 0) _Peek(true);
    else if (strcmp(word,"PPOKE") == 0) _Poke(true);
    else if (strcmp(word,"SOUND") == 0) _Sound();
    else if (strcmp(word,"CART") == 0) _Cartridge();
    else if (strcmp(word,"EJECT") == 0) { CARTRemove();MACHReset();_Reply("OK"); }
    else if (strcmp(word,"RESET") == 0) { MACHReset();_Reply("OK"); }
    else if (strcmp(word,"PAUSE") == 0) { paused = true;_Reply("OK"); }
    else if (strcmp(word,"RESUME") == 0) { paused = false;_Reply("OK"); }
    else _Error("unknown command",0);
    strcat(reply,"\n");
    COMSerialWriteBlock((const uint8_t *)reply,strlen(reply));
    if (strcmp(word,"BYE") == 0) { connected = false;COMSetLogging(true); }
}

/**
 * @brief      Do any commands that have come in, for up to 20ms.
 */
void CTLUpdate(void) {
    uint32_t start = COMClock();
    int c;
    while (COMClock() - start < TIME_SLICE_MS && (c = COMSerialRead()) >= 0) {
        if (c == '\n' || c == '\r') {
            command[commandLength] = '\0';
            if (commandLength > 0) {
                lastCommand = COMClock();
                _Execute();
            }
            commandLength = 0;
        } else if (commandLength < LINE_SIZE - 1) {
            command[commandLength++] = c;
        }
    }
    if (connected && COMClock() - lastCommand > TIMEOUT_MS) {                       // Gone quiet : the log back.
        connected = false;COMSetLogging(true);
    }
}

/**
 * @return     true if the machine is paused (PAUSE).
 */
bool CTLIsPaused(void) {
    return paused;
}
