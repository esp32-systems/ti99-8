// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      menu.c
//      Purpose :   The emulator's menu (F10) and cartridge loader (F7), drawn over the picture,
//                  the same on the PC and the board. The machine stops while either is up.
//      Date :      18th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      While it is up the menu is the video source : it draws the machine's picture (which
//      stays as it was, the machine being stopped), then its box over that. The box is drawn
//      from the display task (on the board, the other core, all the time) : so it is made
//      each time round the main loop in the screen not shown, and the two are swapped only
//      when it has changed. The one shown is never half made.
//
// *******************************************************************************************
// *******************************************************************************************

#include <string.h>
#include <ctype.h>
#include <strings.h>
#include <stdio.h>
#include <stdarg.h>
#include "machine.h"
#include "usb_keycodes.h"
#ifdef CPU_DEBUGGER
#include "cpu_debugger.h"
#endif

#define COLS            (36)                                                        // Characters across the box (16 x 16)
#define ROWS            (24)                                                        // Lines in the box, at most.
#define CHAR_SIZE       (16)
#define BORDER          (8)

#define C_TEXT          (15)                                                        // TMS9918 colours : white,
#define C_TITLE         (11)                                                        // light yellow,
#define C_HELP          (7)                                                         // cyan,
#define C_ERROR         (9)                                                         // light red,
#define C_BAR           (4)                                                         // dark blue (the cursor),
#define C_BOX           (OUT_VIDEO_BLACK)                                           // black.

#define MAX_FILES       (128)
#define LIST_ROWS       (16)                                                        // Files shown at once.

typedef enum { CLOSED,MAIN,LOADER } MENUSTATE;

static MENUSTATE state = CLOSED;
typedef struct {
    char text[ROWS][COLS+1];                                                        // What the box shows,
    uint8_t colour[ROWS];                                                           // each line's colour,
    int rows;                                                                       // how many lines,
    int cursor;                                                                     // the line with the cursor bar.
} SCREEN;

static SCREEN screens[2];                                                           // The one drawn (shown), and the
static volatile int shown = 0;                                                      // other, made each time round.
static SCREEN *build = &screens[1];
static bool sourceSet = false;                                                      // The menu is the video source.
static const OUTVIDEOSOURCE *machineVideo;                                          // The picture under it.

static const char *cartDirectory = "";
static bool muted = false;
static int speedIndex = 1;
static const int speeds[] = { 50,100,200,400 };
static char message[COLS+1];                                                        // An error, shown in the box.

typedef struct { char name[FS_MAXFILENAMESIZE+1];char title[33];bool good,folder; } CARTFILE;
static char folder[FS_MAXFILENAMESIZE+1];                                           // The loader's folder (in cartDirectory).
static CARTFILE files[MAX_FILES];
static int fileCount = 0,fileSelect = 0,fileTop = 0;

static int mainSelect = 0;
static bool loaderOnly = false;                                                     // Opened with F7 : Esc closes it.

typedef enum { M_LOAD,M_REMOVE,M_RESET,M_SOUND,M_SPEED,M_DEBUG,M_QUIT,M_COUNT } MAINITEM;

// *******************************************************************************************
//
//                                          Drawing
//
// *******************************************************************************************

/**
 * @brief      Draw line y : the machine's picture, then the box over it.
 */
static void RenderLine(int y,uint8_t *pixels) {
    machineVideo->renderLine(y,pixels);
    const SCREEN *s = &screens[shown];
    int rows = s->rows;
    int height = rows * CHAR_SIZE + BORDER * 2,width = COLS * CHAR_SIZE + BORDER * 2;
    int top = (OUT_VIDEO_HEIGHT - height) / 2,left = (OUT_VIDEO_WIDTH - width) / 2;
    if (y < top || y >= top + height) return;
    uint8_t *p = pixels + left;
    if (y < top + 2 || y >= top + height - 2) {                                     // The frame, top and bottom.
        memset(p,C_TEXT,width);return;
    }
    memset(p,C_BOX,width);
    p[0] = p[1] = p[width-1] = p[width-2] = C_TEXT;                                 // The frame, sides.
    int line = y - top - BORDER;
    if (line < 0 || line >= rows * CHAR_SIZE) return;
    int row = line / CHAR_SIZE;
    uint8_t ink = s->colour[row],paper = C_BOX;
    if (row == s->cursor) {
        paper = C_BAR;
        memset(p + BORDER - 4,C_BAR,COLS * CHAR_SIZE + 8);
    }
    const uint8_t *font = DSPGetSystemFont() + ((line % CHAR_SIZE) / 2);            // Each font line twice.
    p += BORDER;
    for (int c = 0;c < COLS && s->text[row][c] != '\0';c++) {
        uint8_t bits = font[(uint8_t)s->text[row][c] * 8];
        for (int b = 0;b < 8;b++) {
            p[0] = p[1] = (bits & 0x80) ? ink : paper;
            p += 2;bits <<= 1;
        }
    }
}

static uint16_t GetPalette(int index) {
    return machineVideo->getPalette(index);
}

static uint32_t PaletteVersion(void) {
    return machineVideo->paletteVersion();
}

static const OUTVIDEOSOURCE menuVideo = { RenderLine,GetPalette,PaletteVersion };

/**
 * @brief      Add a line to the box.
 */
static void Line(uint8_t ink,const char *format,...) __attribute__((format(printf,2,3)));
static void Line(uint8_t ink,const char *format,...) {
    if (build->rows >= ROWS) return;
    va_list args;
    va_start(args,format);
    vsnprintf(build->text[build->rows],COLS+1,format,args);
    va_end(args);
    build->colour[build->rows++] = ink;
}

// *******************************************************************************************
//
//                                      The main menu
//
// *******************************************************************************************

static bool ItemShown(MAINITEM item) {
    #ifndef CPU_DEBUGGER
    if (item == M_DEBUG) return false;
    #endif
    #ifndef RUNTIME
    if (item == M_QUIT) return false;                                               // The board has nothing to quit to.
    #endif
    return true;
}

static void DrawMain(void) {
    memset(build,0,sizeof(SCREEN));build->cursor = -1;
    Line(C_TITLE," TI-99/8");
    Line(C_TEXT," Cartridge : %.22s",CARTTitle()[0] != '\0' ? CARTTitle() : "none");
    Line(C_TEXT,"%s","");
    for (int i = 0;i < M_COUNT;i++) {
        if (!ItemShown(i)) continue;
        if (i == mainSelect) build->cursor = build->rows;
        switch (i) {
            case M_LOAD:    Line(C_TEXT,"  Load a cartridge          F7");break;
            case M_REMOVE:  Line(C_TEXT,"  Remove the cartridge");break;
            case M_RESET:   Line(C_TEXT,"  Reset");break;
            case M_SOUND:   Line(C_TEXT,"  Sound : %s",muted ? "off" : "on");break;
            case M_SPEED:   Line(C_TEXT,"  Speed : %d%%",speeds[speedIndex]);break;
            case M_DEBUG:   Line(C_TEXT,"  CPU debugger              F6");break;
            case M_QUIT:    Line(C_TEXT,"  Quit");break;
        }
    }
    Line(C_TEXT,"%s","");
    if (message[0] != '\0') Line(C_ERROR," %s",message);
    Line(C_HELP," Up, Down, Enter. Left, Right");
    Line(C_HELP," change. Esc or F10 : back.");
}

// *******************************************************************************************
//
//                                     The cartridge loader
//
// *******************************************************************************************

/**
 * @brief      The .ti8 files in the cartridge directory, in name order, with their titles.
 */
static void ReadDirectory(void) {
    fileCount = 0;fileSelect = 0;fileTop = 0;
    int32_t handle = FSOpenDirectory(folder[0] != '\0' ? folder : "/");
    if (handle < 0) {                                                               // (Gone : back to the top.)
        folder[0] = '\0';
        handle = FSOpenDirectory("/");
        if (handle < 0) return;
    }
    if (folder[0] != '\0') {                                                        // [..] : up a folder.
        CARTFILE *f = &files[fileCount++];
        strcpy(f->name,"..");strcpy(f->title,"[..]");
        f->good = f->folder = true;
    }
    static FSOBJECTINFO info;
    while (fileCount < MAX_FILES && FSReadDirectory(handle,&info) == 0) {
        size_t n = strlen(info.name);
        bool isFolder = info.isDirectory && info.name[0] != '.' &&                 // (Not the drives' folders.)
                !(strncasecmp(info.name,"dsk",3) == 0 && isdigit((unsigned char)info.name[3]) && info.name[4] == '\0');
        if (!isFolder && (info.isDirectory || n < 4 || strcasecmp(info.name + n - 4,".ti8") != 0)) continue;
        CARTFILE *f = &files[fileCount];
        if (strlen(folder) + n + 2 > sizeof(f->name)) continue;                     // Too long a name.
        strcpy(f->name,folder);
        if (folder[0] != '\0') strcat(f->name,"/");
        strcat(f->name,info.name);
        fileCount++;
        f->good = isFolder;f->folder = isFolder;
        snprintf(f->title,sizeof(f->title),isFolder ? "[%.30s]" : "%.32s",info.name);
        if (isFolder) continue;
        int32_t h = FSOpen(f->name);                                                // Its title, if it is good.
        static uint8_t header[256];
        if (h >= 0) {
            char title[33];
            if (FSRead(h,header,sizeof(header)) == sizeof(header) && CARTCheckHeader(header,-1,title) == NULL) {
                f->good = true;
                if (title[0] != '\0') snprintf(f->title,sizeof(f->title),"%.32s",title);
            }
            FSClose(h);
        }
    }
    FSCloseDirectory(handle);
    for (int i = (folder[0] != '\0') ? 2 : 1;i < fileCount;i++) {                   // [..], folders, then by title.
        for (int j = i;j > 0;j--) {
            CARTFILE *a = &files[j-1],*b = &files[j];
            if (a->folder != b->folder ? b->folder : strcasecmp(a->title,b->title) > 0) {
                CARTFILE t = *b;*b = *a;*a = t;
            } else break;
        }
    }
}

//
//      Up a folder (from the top of the storage, nowhere).
//
static void FolderUp(void) {
    char *slash = strrchr(folder,'/');
    if (slash != NULL) *slash = '\0'; else folder[0] = '\0';
    ReadDirectory();
}

static void DrawLoader(void) {
    memset(build,0,sizeof(SCREEN));build->cursor = -1;
    Line(C_TITLE," Load a cartridge");
    Line(C_TEXT," From : %.27s",folder[0] != '\0' ? folder : "/");
    Line(C_TEXT,"%s","");
    if (fileCount == 0) Line(C_ERROR,"  No .ti8 files or folders there.");
    for (int i = fileTop;i < fileCount && i < fileTop + LIST_ROWS;i++) {
        if (i == fileSelect) build->cursor = build->rows;
        Line(files[i].good ? C_TEXT : C_ERROR,"  %.32s",files[i].title);
    }
    Line(C_TEXT,"%s","");
    if (message[0] != '\0') Line(C_ERROR," %s",message);
    Line(C_HELP," Enter : load it, or open it. Backspace : up.");
    Line(C_HELP," Esc : back. (%d of %d)",fileCount == 0 ? 0 : fileSelect + 1,fileCount);
}

// *******************************************************************************************
//
//                                     Keys and actions
//
// *******************************************************************************************

static const uint8_t watched[] = { KEY_F10,KEY_F7,KEY_UP,KEY_DOWN,KEY_LEFT,KEY_RIGHT,KEY_ENTER,KEY_ESC,KEY_PAGEUP,KEY_PAGEDOWN,KEY_BACKSPACE };
static bool wasDown[sizeof(watched)];
static uint8_t pressed[sizeof(watched)];

/**
 * @brief      Look at the keys : pressed[] true for each just pressed.
 */
static void ScanKeys(void) {
    for (size_t i = 0;i < sizeof(watched);i++) {
        bool down = KBDIsUSBKeyDown(watched[i]);
        pressed[i] = down && !wasDown[i];
        wasDown[i] = down;
    }
}

static bool Pressed(uint8_t key) {
    for (size_t i = 0;i < sizeof(watched);i++) if (watched[i] == key) return pressed[i];
    return false;
}

static void Open(MENUSTATE newState) {
    if (state == CLOSED) VIDSetMute(true);                                          // Quiet while stopped.
    state = newState;
    message[0] = '\0';
    if (state == LOADER) ReadDirectory();
}

static void Close(void) {
    state = CLOSED;
    OUTSetVideoSource(VIDVideoSource());
    sourceSet = false;
    VIDSetMute(muted);
}

static void MainKeys(void) {
    int dir = (Pressed(KEY_DOWN) ? 1 : 0) - (Pressed(KEY_UP) ? 1 : 0);
    if (dir != 0) {
        do { mainSelect = (mainSelect + dir + M_COUNT) % M_COUNT; } while (!ItemShown(mainSelect));
    }
    int change = (Pressed(KEY_RIGHT) ? 1 : 0) - (Pressed(KEY_LEFT) ? 1 : 0);
    if (Pressed(KEY_ENTER)) change = 1;
    if (change == 0) return;
    message[0] = '\0';
    switch (mainSelect) {
        case M_LOAD:    if (Pressed(KEY_ENTER)) { loaderOnly = false;Open(LOADER); } break;
        case M_REMOVE:  if (Pressed(KEY_ENTER)) { CARTRemove();MACHReset();Close(); } break;
        case M_RESET:   if (Pressed(KEY_ENTER)) { MACHReset();Close(); } break;
        case M_SOUND:   muted = !muted;break;
        case M_SPEED:
            speedIndex = (speedIndex + change + 4) % 4;
            MACHSetSpeed(speeds[speedIndex]);
            break;
        case M_DEBUG:
            #ifdef CPU_DEBUGGER
            if (Pressed(KEY_ENTER)) { Close();DBGStop(); }
            #endif
            break;
        case M_QUIT:
            #ifdef RUNTIME
            if (Pressed(KEY_ENTER)) SYSExit(0);
            #endif
            break;
    }
}

static void LoaderKeys(void) {
    int move = (Pressed(KEY_DOWN) ? 1 : 0) - (Pressed(KEY_UP) ? 1 : 0);
    move += (Pressed(KEY_PAGEDOWN) ? LIST_ROWS : 0) - (Pressed(KEY_PAGEUP) ? LIST_ROWS : 0);
    if (move != 0 && fileCount > 0) {
        fileSelect += move;
        if (fileSelect < 0) fileSelect = 0;
        if (fileSelect >= fileCount) fileSelect = fileCount - 1;
        if (fileSelect < fileTop) fileTop = fileSelect;
        if (fileSelect >= fileTop + LIST_ROWS) fileTop = fileSelect - LIST_ROWS + 1;
        message[0] = '\0';
    }
    if (Pressed(KEY_BACKSPACE) && folder[0] != '\0') { FolderUp();return; }         // Backspace : up a folder.
    if (Pressed(KEY_ENTER) && fileCount > 0 && files[fileSelect].folder) {          // A folder : into it ([..] up).
        if (strcmp(files[fileSelect].name,"..") == 0) FolderUp();
        else { strcpy(folder,files[fileSelect].name);ReadDirectory(); }
        return;
    }
    if (Pressed(KEY_ENTER) && fileCount > 0) {
        const char *error = CARTLoad(files[fileSelect].name);
        if (error == NULL) {
            LOG("Cartridge : %s",CARTTitle());
            MACHReset();Close();
        } else {
            snprintf(message,sizeof(message),"%.34s",error);
        }
    }
}

// *******************************************************************************************
//
//                                      Used by main.c
//
// *******************************************************************************************

/**
 * @brief      Where the cartridge loader looks, and whether the sound starts off.
 *
 * @param[in]  directory  The directory, on the storage ("" : the top)
 * @param[in]  mute       Sound off
 */
void MENUInitialise(const char *directory,bool mute) {
    cartDirectory = directory;
    strncpy(folder,directory,sizeof(folder)-1);folder[sizeof(folder)-1] = '\0';      // The loader starts there.
    muted = mute;
    VIDSetMute(muted);
    ScanKeys();
}

/**
 * @brief      The speed the machine was started at, so the menu shows it.
 */
void MENUSetSpeed(int percent) {
    for (int i = 0;i < 4;i++) if (speeds[i] == percent) speedIndex = i;
}

/**
 * @return     true if the menu or the loader is up.
 */
bool MENUIsUp(void) {
    return state != CLOSED;
}

/**
 * @brief      Each time round the main loop : F10 and F7, and the keys while it is up.
 *
 * @return     true if it is up (the machine is stopped).
 */
bool MENUUpdate(void) {
    ScanKeys();
    if (state == CLOSED) {
        if (Pressed(KEY_F10)) { loaderOnly = false;Open(MAIN); }
        else if (Pressed(KEY_F7)) { loaderOnly = true;Open(LOADER); }
    } else if (Pressed(KEY_ESC) || Pressed(KEY_F10)) {
        if (state == LOADER && !loaderOnly) { state = MAIN;message[0] = '\0'; }     // The loader : back to the menu.
        else Close();
    } else if (state == MAIN) {
        MainKeys();
    } else {
        LoaderKeys();
    }
    if (state == CLOSED) return false;
    if (state == MAIN) DrawMain();
    if (state == LOADER) DrawLoader();
    if (memcmp(build,&screens[shown],sizeof(SCREEN)) != 0) {                        // Changed : show it.
        shown = 1 - shown;
        build = &screens[1 - shown];
    }
    if (!sourceSet) {                                                               // Just opened : now there is a box.
        machineVideo = VIDVideoSource();
        OUTSetVideoSource(&menuVideo);
        sourceSet = true;
    }
    return true;
}
