// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ti8_typing.c
//      Purpose :   Types text on the TI-99/8's keyboard, and chooses from its menu.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Keys are pressed one at a time, from 3s after the start. Each is held for 6 frames, then up for 6 (45 after
//      ENTER) ; SHIFT or CTRL goes down first. In the text \\n is ENTER, \\p a second's pause, and \\cX CTRL X.
//
//      A choice : a key at the title, then the letter when the menu shows it. Text waits until then.
//

#include <ctype.h>
#include <string.h>
#include "ti8_local.h"

#define FIRST_WAIT      (180)                                                       // Frames
#define TEXT_SIZE       (4096)

typedef enum { BOOT_NONE,BOOT_TITLE,BOOT_MENU,BOOT_WAIT } BOOTSTAGE;

static char buffer[TEXT_SIZE + 8];
static const char *typing = buffer;                                                 // What is left
static int timer = FIRST_WAIT;
static int column = 0,bit = 0,stage = 0;                                            // Stage 1 : SHIFT is down, 2 : the key is
static bool enter = false;
static char bootChoice = 0;
static BOOTSTAGE bootStage = BOOT_NONE;
static int bootWait = 0;
static char bootText[TEXT_SIZE] = "";                                               // Held until it has been chosen

/**
 * @brief      Type text. What was still to be typed is forgotten.
 */
void TI8Type(const char *text) {
    char *to = (bootStage != BOOT_NONE) ? bootText : buffer;
    strncpy(to,text,TEXT_SIZE - 1);to[TEXT_SIZE - 1] = '\0';
    if (to == buffer) typing = buffer;
    if (TI8GetFrameCount() != 0) timer = 1;
}

int TI8TypingLeft(void) { return bootStage != BOOT_NONE ? (int)strlen(bootText) + 1 : (int)strlen(typing) + (stage != 0); }

/**
 * @brief      Choose from the menu, once it has started : a letter, or 0 for none.
 */
void TI8SetBoot(char choice) {
    bootChoice = isalpha((unsigned char)choice) ? toupper((unsigned char)choice) : 0;
    bootStage = (bootChoice != 0) ? BOOT_TITLE : BOOT_NONE;
    bootWait = 0;
}

void TYPReset(void) {
    if (stage != 0) { T9901ForceKeys(column,0);T9901ForceKeys(0,0); }
    stage = 0;
    typing = buffer;buffer[0] = '\0';timer = FIRST_WAIT;
    bootStage = BOOT_NONE;bootText[0] = '\0';
}

static void _TypeNext(void) {
    if (stage == 1) { T9901ForceKeys(column,(uint16_t)(1 << bit));stage = 2;timer = 6;return; }
    if (stage == 2) {                                                               // Let go
        T9901ForceKeys(column,0);T9901ForceKeys(0,0);
        stage = 0;timer = enter ? 45 : 6;return;
    }
    if (*typing == '\0') return;
    char ch = *typing++;
    bool shift = false,control = false;
    if (ch == '\\' && *typing == 'p') { typing++;timer = 60;return; }
    if (ch == '\\' && *typing == 'n') { ch = '\n';typing++; }
    if (ch == '\\' && *typing == 'c' && typing[1] != '\0') { control = true;ch = (char)tolower((unsigned char)typing[1]);typing += 2; }
    if (ch == '\r') ch = '\n';
    if (!T9901FindKey(ch,&column,&bit,&shift)) return;
    enter = (ch == '\n');
    if (shift || control) {
        T9901ForceKeys(0,(uint16_t)((shift ? 1 << 7 : 0) | (control ? 1 << 8 : 0)));stage = 1;timer = 2;return;
    }
    T9901ForceKeys(column,(uint16_t)(1 << bit));
    stage = 2;timer = 6;
}

static bool _ScreenShows(const char *find) {
    char text[48];
    for (int i = 0;i < 24;i++) {
        VIDScreenText(i,text);
        if (strstr(text,find) != NULL) return true;
    }
    return false;
}

static void _BootNext(void) {
    if (bootStage == BOOT_NONE || *typing != '\0' || stage != 0) return;
    if (bootWait > 0) { bootWait--;return; }
    char line[8];
    snprintf(line,sizeof(line),"[%c] FOR",bootChoice);
    if (bootStage == BOOT_TITLE && _ScreenShows("PRESS ANY KEY")) {
        strcpy(buffer," ");typing = buffer;timer = 1;bootStage = BOOT_MENU;
    } else if (bootStage == BOOT_MENU && _ScreenShows(line)) {                      // It takes keys a little after it is shown
        bootStage = BOOT_WAIT;bootWait = 60;
    } else if (bootStage == BOOT_WAIT) {
        snprintf(buffer,sizeof(buffer),"%c\\p\\p%s",tolower((unsigned char)bootChoice),bootText);
        typing = buffer;timer = 1;bootStage = BOOT_NONE;
    }
}

/**
 * @brief      A frame has gone.
 */
void TYPFrame(void) {
    _BootNext();
    if (--timer <= 0) _TypeNext();
}
