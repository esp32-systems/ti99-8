// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ti8_insert.c
//      Purpose :   Puts a cartridge in, by its file's name.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <string.h>
#include "ti8_local.h"

static char current[FS_MAXFILENAMESIZE+1] = "";
static const char *error = NULL;

const char *TI8GetCartridge(void) { return current[0] == '\0' ? NULL : current; }
const char *TI8GetCartridgeError(void) { return error; }

/**
 * @brief      Put one in, or take it out, and reset.
 *
 * @return     false if it isn't one. The old one is then out, and it has reset too.
 */
bool TI8InsertCartridge(const char *name) {
    error = NULL;
    current[0] = '\0';
    CARTRemove();
    if (name != NULL) {
        error = strlen(name) > FS_MAXFILENAMESIZE ? "the name is too long" : CARTLoad(name);
        if (error == NULL) strcpy(current,name); else LOG("%s : %s",name,error);
    }
    TI8Reset();
    return error == NULL;
}
