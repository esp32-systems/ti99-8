// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      control.c
//      Purpose :   Control of the TI-99/8 from the PC, over the serial link.
//      Date :      19th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A program on the PC (source/scripts/control.py) sends commands over the serial
//      link : on the board the USB-C port the log uses, in the runtime a TCP port (-control).
//      They are done by CTLUpdate(), between the TI-99/8's frames. (From the C65 emulator's.)
//
//      A command is a line of text : a word, then its arguments, separated by spaces. Every
//      number, and every name or data, is in hex (names and data as two digits a byte), so
//      nothing needs quoting. The reply is a line : "OK", perhaps followed by a space and
//      the answer, or "ERR" and a message.
//
//      HELLO                       Start : the log is turned off. OK TI8CONTROL <version>
//      BYE                         End : the log is turned on again (also after 10s silence).
//      STATUS                      OK <paused> <frames to run> <frame count>
//      DIR <dir>                   OK <entries> : each <D or F>:<size>:<name>, comma separated
//      READ <file> <offset> <n>    OK <data> : up to n bytes (n up to 4096) from offset
//      WRITE <file> <offset> <data>   Write into an existing file (extending it at its end)
//      CREATE <file>               A new empty file (replacing any)
//      DELETE <file>               Delete a file, or an empty directory
//      RENAME <old> <new>
//      MKDIR <dir>
//      CART [<file>]               Put a cartridge (on the storage) in, and reset ; alone, take it out
//      GETCART                     OK <name> : its file (none : OK and no name)
//      REGS                        OK <pc> <wp> <st> <r0> ... <r15>
//      SETREG <reg> <value>        PC WP ST R0-R15
//      PEEK <address> <n>          OK <bytes> : up to 4096, as the CPU sees it, with no effect on the hardware
//      POKE <address> <bytes>      As the CPU writes
//      PPEEK, PPOKE                The same, of physical memory (24 bits)
//      SCREEN                      OK <text> : the screen's 24 lines, each ended by a new line
//      TYPE [text]                 Type it. OK <characters left>
//      BOOT <letter>               Choose this from the menu, once it has started
//      50HZ [n], EXPANSION [n]     313 lines a frame ; the 128K of RAM. 1 or 0. OK <n>. Changing one resets
//      RUN <frames>                Run that many frames, then pause
//      RESET                       Reset the TI-99/8 (the cartridge stays in)
//      PAUSE, RESUME               Stop and start it
//      KEYS <modifiers> [codes]    Hold these USB keys (hex pairs, 6 at most), until the next KEYS
//      MENU                        OK, and if the menu is open the row chosen and its text, 40 x 20
//      SOUND                       OK <data> : the last 10ms played, 16 bit samples, left, right
//      LINE <y>                    OK <count><colour>... : a line of the display (720), count 3
//                                  digits, colour 6 (red, green, blue) ; or = as the one above
//      SPEED [n]                   Speed : 1-16 times, 0 flat out. OK <speed>
//      STATS                       OK <us> <cycles> <us busy> <frames> <drawn> <free memory>
//      PROFILE                     OK <cycles a second> <machine> <video> <control> <menu> <update> : the main loop's
//                                  time, in cycles, totals
//      TASKS                       OK <name>:<core>:<us>, ... since the last TASKS (the board)
//

#include <string.h>
#include <stdlib.h>
#include <strings.h>
#include <ctype.h>
#include "control_module.h"
#include "tms9995_module.h"
#include "ti8_module.h"
#include "keyboard_module.h"
#include "sound_module.h"
#include "storage_module.h"
#include "display_module.h"

#define VERSION         (1)
#define MAX_DATA        (4096)                                                      // Bytes a command or reply carries
#define LINE_SIZE       (DSP_WIDTH * 9 + 64)                                        // (A LINE, with every pixel different)
#define TIMEOUT_MS      (10000)                                                     // Silence : the log comes back.
#define TIME_SLICE_MS   (20)                                                        // Longest CTLUpdate() runs for

static char command[LINE_SIZE];                                                     // The line coming in
static int commandLength = 0;
static char reply[LINE_SIZE];                                                       // The line going out
static uint8_t data[MAX_DATA];
static bool connected = false;
static uint32_t lastCommand;

// *******************************************************************************************
//
//                                      Arguments
//
// *******************************************************************************************

static char *arguments[4];
static int argumentCount;

#define CTL_OWN_Zero
#define CTL_OWN_Report
#define CTL_OWN_Profile
#define CTL_OWN_Network
#define CTL_NO_Zero
#define CTL_NO_Report
#define CTL_NO_Network
static bool waiting = false;                                                        // For the ROMs : there is no machine
static const CTLMENU *menu = NULL;
#include "control_shared.h"

// *******************************************************************************************
//
//                                      TI-99/8 commands
//
// *******************************************************************************************

static void _Cartridge(void) {
    char name[FS_MAXFILENAMESIZE+1];
    if (argumentCount < 2) { TI8InsertCartridge(NULL);_Reply("OK");return; }
    if (!_Name(1,name)) { _Error("name",0);return; }
    if (!TI8InsertCartridge(name)) { _Error(TI8GetCartridgeError(),0);return; }
    _Reply("OK");
}

static void _GetCartridge(void) {
    const char *name = TI8GetCartridge();
    _Reply("OK");
    if (name != NULL) { strcat(reply," ");_AddHex((const uint8_t *)name,strlen(name)); }
}

static uint16_t _RegisterAddress(int n) { return (uint16_t)(tms9995.wp + n * 2); }

static void _Registers(void) {
    _Reply("OK");
    _AddText(" %04X",tms9995.pc);_AddText(" %04X",tms9995.wp);_AddText(" %04X",tms9995.st);
    for (int i = 0;i < 16;i++) _AddText(" %04X",(TI8Peek(_RegisterAddress(i)) << 8) | TI8Peek(_RegisterAddress(i) + 1));
}

static void _SetRegister(void) {
    uint32_t value;
    if (argumentCount < 3 || !_Number(2,&value)) { _Error("arguments",0);return; }
    const char *r = arguments[1];
    const int n = atoi(r + 1);
    if (strcasecmp(r,"PC") == 0) tms9995.pc = value & 0xFFFE;
    else if (strcasecmp(r,"WP") == 0) tms9995.wp = value & 0xFFFE;
    else if (strcasecmp(r,"ST") == 0) tms9995.st = value;
    else if (toupper(r[0]) == 'R' && isdigit((uint8_t)r[1]) && n < 16) {
        TI8Poke(_RegisterAddress(n),value >> 8);TI8Poke(_RegisterAddress(n) + 1,value);
    } else { _Error("register",0);return; }
    _Reply("OK");
}

static void _Peek(bool physical) {
    uint32_t address,count;
    if (!_Number(1,&address) || !_Number(2,&count) || count > MAX_DATA) { _Error("arguments",0);return; }
    for (uint32_t i = 0;i < count;i++) data[i] = physical ? TI8PhysicalPeek(address + i) : TI8Peek(address + i);
    _Reply("OK ");
    _AddHex(data,count);
}

static void _Poke(bool physical) {
    uint32_t address;
    const int count = _Bytes(2,data,MAX_DATA);
    if (!_Number(1,&address) || count < 0) { _Error("arguments",0);return; }
    for (int i = 0;i < count;i++) if (physical) TI8PhysicalPoke(address + i,data[i]); else TI8Poke(address + i,data[i]);
    _Reply("OK");
}

static void _Screen(void) {
    char line[48];
    _Reply("OK ");
    for (int i = 0;i < 24;i++) {
        TI8GetText(i,line);strcat(line,"\n");
        _AddHex((const uint8_t *)line,strlen(line));
    }
}

static void _Boot(void) {
    if (argumentCount < 2 || !isalpha((uint8_t)arguments[1][0])) { _Error("arguments",0);return; }
    TI8SetBoot(arguments[1][0]);
    _Reply("OK");
}

static void _Type(void) {
    if (argumentCount > 1) {
        const int count = _Bytes(1,data,MAX_DATA - 1);
        if (count < 0) { _Error("arguments",0);return; }
        data[count] = '\0';
        TI8Type((const char *)data);
    }
    _Reply("OK");_AddText(" %X",TI8TypingLeft());
}

//
//      50HZ and EXPANSION.
//
static void _Setting(int (*get)(void),void (*set)(int)) {
    uint32_t n;
    if (argumentCount > 1) {
        if (!_Number(1,&n) || n > 1) { _Error("arguments",0);return; }
        if ((int)n != get()) set(n);
    }
    _Reply("OK");_AddText(" %X",get());
}

static void _Speed(void) {
    uint32_t n;
    if (argumentCount > 1) {
        if (!_Number(1,&n) || n > TI8_MAX_SPEED) { _Error("arguments",0);return; }
        TI8SetSpeed(n);
    }
    _Reply("OK");_AddText(" %X",TI8GetSpeed());
}

static void _AddHex64(int64_t v) {                                                  // " <hex>", or " -1"
    int n = strlen(reply);
    if (v < 0) snprintf(reply + n,LINE_SIZE - n," -1");
    else snprintf(reply + n,LINE_SIZE - n," %llX",(unsigned long long)v);
}

static void _Statistics(void) {
    _Reply("OK");
    _AddHex64(COMClockMicroseconds());_AddHex64(tms9995.totalCycles);_AddHex64(ti8BusyMicroseconds);
    _AddText(" %X",TI8GetFrameCount());_AddText(" %X",TI8GetFramesDrawn());_AddText(" %X",COMGetFreeSystemMemory());
}

static void _Profile(void) {
    _Reply("OK");
    _AddText(" %X",TI8CycleRate());
    for (int i = 0;i < PROF_COUNT;i++) _AddHex64(ti8Profile[i]);
}

void CTLSetMenu(const CTLMENU *m) { menu = m; }

static void _Menu(void) {
    _Reply("OK");
    if (menu == NULL || !menu->isOpen()) return;
    _AddText(" %X ",menu->selected());
    for (int row = 0;row < menu->rows;row++) _AddHex((const uint8_t *)menu->text(row),menu->columns);
}

static void _Run(void) {
    uint32_t frames;
    if (!_Number(1,&frames)) { _Error("arguments",0);return; }
    TI8RunFrames(frames);
    TI8DrawNextFrame();                                                              // (So a picture is of now.)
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
        snprintf(reply,LINE_SIZE,"OK TI8CONTROL %d",VERSION);
    } else if (!connected) {                                                        // Anything else first : ignored.
        return;
    } else if (waiting && strcmp(word,"STATUS") == 0) { _Reply("OK 1 0 0");         // Paused
    } else if (waiting && !_IsForFiles(word)) { _Error("it isn't ready",0);
    } else if (strcmp(word,"BYE") == 0) { _Reply("OK"); }
    else if (strcmp(word,"STATUS") == 0) { _Reply("OK");_AddText(" %d",TI8IsPaused());_AddText(" %X",TI8FramesLeft());_AddText(" %X",TI8GetFrameCount()); }
    else if (strcmp(word,"CART") == 0) _Cartridge();
    else if (strcmp(word,"GETCART") == 0) _GetCartridge();
    else if (strcmp(word,"MENU") == 0) _Menu();
    else if (strcmp(word,"REGS") == 0) _Registers();
    else if (strcmp(word,"SETREG") == 0) _SetRegister();
    else if (strcmp(word,"PEEK") == 0) _Peek(false);
    else if (strcmp(word,"PPEEK") == 0) _Peek(true);
    else if (strcmp(word,"POKE") == 0) _Poke(false);
    else if (strcmp(word,"PPOKE") == 0) _Poke(true);
    else if (strcmp(word,"SCREEN") == 0) _Screen();
    else if (strcmp(word,"BOOT") == 0) _Boot();
    else if (strcmp(word,"TYPE") == 0) _Type();
    else if (strcmp(word,"50HZ") == 0) _Setting(TI8GetFiftyHz,TI8SetFiftyHz);
    else if (strcmp(word,"EXPANSION") == 0) _Setting(TI8GetExpansion,TI8SetExpansion);
    else if (strcmp(word,"RUN") == 0) _Run();
    else if (strcmp(word,"SPEED") == 0) _Speed();
    else if (strcmp(word,"STATS") == 0) _Statistics();
    else if (strcmp(word,"PROFILE") == 0) _Profile();
    else if (strcmp(word,"RESET") == 0) { TI8Reset();_Reply("OK"); }
    else if (strcmp(word,"PAUSE") == 0) { TI8Pause(true);TI8DrawNextFrame();_Reply("OK"); }
    else if (strcmp(word,"RESUME") == 0) { TI8Pause(false);_Reply("OK"); }
    else if (_SharedCommand(word)) { }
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
                _Execute();
                lastCommand = COMClock();                                           // (Afterwards, as some take a while.)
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
