// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      psram.c
//      Purpose :   The application's block of PSRAM, from ESP-IDF's PSRAM heap.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#ifndef RUNTIME                                                                     // The runtime has its own (psram.c).

#include "psram_module.h"
#include "psram_module_local.h"
#include "esp_heap_caps.h"

static uint8_t *block = NULL;
static uint32_t blockSize = 0;

/**
 * @brief      Initialise the PSRAM : allocate the application's block of it.
 */
void PSRInitialise(void) {
    static bool isInitialised = false;
    if (isInitialised) return;
    isInitialised = true;
    COMInitialise();
    block = heap_caps_malloc(PSRAM_BLOCK_SIZE,MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (block == NULL) {                                                            // Say so, as it is probably a
        LOG("No PSRAM available");                                                  // hardware (or setting) problem.
    } else {
        blockSize = PSRAM_BLOCK_SIZE;
        memset(block,0,blockSize);
        LOG("PSRAM : %d MB at $%08x",(int)(blockSize / (1024*1024)),(unsigned)(uintptr_t)block);
    }
}

/**
 * @return     The size of the block of PSRAM, in bytes : 0 if there is none.
 */
uint32_t PSRGetMemorySize(void) {
    return blockSize;
}

/**
 * @return     The address of the block of PSRAM, NULL if there is none.
 */
uint8_t *PSRGetMemoryAddress(void) {
    return block;
}

#endif
