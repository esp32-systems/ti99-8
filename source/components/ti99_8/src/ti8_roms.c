// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ti8_roms.c
//      Purpose :   Joins the TI-99/8's ROM files into the pieces the machine reads.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      There are 27, as MAME's ti99_8 set has them : ROM0, ROM1, the Pascal ROM, 22 GROMs of 6K in four libraries, and
//      the two halves of the speech ROM. The machine wants each library in one piece.
//

#include <stdlib.h>
#include <string.h>
#include "ti8_local.h"

const uint8_t *rom0,*rom1,*pascalROM,*speechROM,*gromSystem,*gromP0,*gromP8,*gromP3;

#define GROM(n,library)     { "g" #n "_" #library ".bin",6144,NULL }
static ROMFILE files[] = {
    { "rom0.u4",8192,NULL },{ "rom1.u25",32768,NULL },{ "pascal.u25a",16384,NULL },
    { "cd2325a.vsm",16384,NULL },{ "cd2326a.vsm",16384,NULL },
    GROM(0,f830),GROM(1,f830),GROM(2,f830),
    GROM(0,f840),GROM(1,f840),GROM(2,f840),GROM(3,f840),GROM(4,f840),GROM(5,f840),GROM(6,f840),GROM(7,f840),
    GROM(0,f850),GROM(1,f850),GROM(2,f850),GROM(3,f850),GROM(4,f850),GROM(5,f850),GROM(6,f850),GROM(7,f850),
    GROM(0,f860),GROM(1,f860),GROM(2,f860),
    { NULL,0,NULL }
};

static const struct { const uint8_t **rom;int first,count; } pieces[] = {
    { &rom0,0,1 },{ &rom1,1,1 },{ &pascalROM,2,1 },{ &speechROM,3,2 },
    { &gromSystem,5,3 },{ &gromP0,8,8 },{ &gromP8,16,8 },{ &gromP3,24,3 }
};

ROMFILE *TI8GetROMFiles(void) { return files; }

/**
 * @brief      They have been loaded : put them together, and free them.
 *
 * @return     false if there is no memory for it.
 */
bool TI8JoinROMs(void) {
    for (unsigned p = 0;p < sizeof(pieces) / sizeof(pieces[0]);p++) {
        const int size = files[pieces[p].first].size;
        uint8_t *joined = malloc(size * pieces[p].count);
        if (joined == NULL) return false;
        for (int i = 0;i < pieces[p].count;i++) {
            memcpy(joined + i * size,files[pieces[p].first + i].data,size);
            ROMFree(&files[pieces[p].first + i]);
        }
        *pieces[p].rom = joined;
    }
    return true;
}
