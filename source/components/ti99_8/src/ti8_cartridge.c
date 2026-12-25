// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ti8_cartridge.c
//      Purpose :   Loading .ti8 cartridges (documents/components/cartridge.md) : the GROMs on the
//                  system library, the ROM at $FF6000 with its banks, Mini Memory's RAM.
//      Date :      18th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <string.h>
#include <stdlib.h>
#include "ti8_local.h"

#define HEADER_SIZE     (256)
#define TABLE_OFFSET    (0x80)
#define MAX_BLOCKS      (32)
#define BANK_SIZE       (0x2000)
#define FLAG_RAM        (0x01)

static char title[33];                                                              // The cartridge's title, "" none.
static uint8_t *image = NULL;                                                       // Its blocks' data (on the heap).
static const uint8_t *rom = NULL;                                                   // The ROM's banks,
static int banks = 0,bank = 0;                                                      // how many, which is in.
static uint8_t ram[0x1000];                                                         // Mini Memory's RAM.
static bool hasRAM = false;

/**
 * @brief      The ROM space with no cartridge, or beyond the ROM ($FF8000-$FF9FFF) : nothing.
 */
static uint8_t _Read(uint16_t offset) {
    if (offset >= BANK_SIZE || rom == NULL) return 0;
    if (hasRAM && offset >= 0x1000) return ram[offset & 0xFFF];
    return rom[bank * BANK_SIZE + offset];
}

/**
 * @brief      A write to the ROM : $6000 + 2n chooses bank n ; Mini Memory's RAM.
 */
static void _Write(uint16_t offset,uint8_t data) {
    if (offset >= BANK_SIZE || rom == NULL) return;
    if (hasRAM && offset >= 0x1000) { ram[offset & 0xFFF] = data;return; }
    if (banks > 1) {
        bank = (offset >> 1) & (banks - 1);
        MEMSetCartridge(rom + bank * BANK_SIZE,hasRAM ? ram : NULL);
    }
}

/**
 * @brief      Take the cartridge out (the caller resets the machine).
 */
void CARTRemove(void) {
    for (int n = 3;n < 8;n++) GROMSet(GROM_SYSTEM,n,NULL,0);
    MEMSetCartridge(NULL,NULL);
    rom = NULL;banks = 0;bank = 0;hasRAM = false;
    free(image);image = NULL;
    title[0] = '\0';
}

/**
 * @return     The cartridge's title, "" if there is none.
 */
const char *CARTTitle(void) {
    return title;
}

bool CARTIsIn(void) { return image != NULL; }

/**
 * @brief      A reset : the first bank (the RAM keeps what it had, as its battery would).
 */
void CARTReset(void) {
    bank = 0;
    if (rom != NULL) MEMSetCartridge(rom,hasRAM ? ram : NULL);
}

/**
 * @brief      Check a header (256 bytes).
 *
 * @param      fileSize   The file's length, or -1 not to check it
 * @param      titleOut   33 bytes for the title, or NULL
 *
 * @return     NULL if it is good, else why not.
 */
const char *CARTCheckHeader(const uint8_t *h,int32_t fileSize,char *titleOut) {
    if (memcmp(h,"TI8C",4) != 0) return "not a .ti8 file";
    if (h[4] != 1) return "unknown .ti8 version";
    int blocks = h[5];
    if (blocks < 1 || blocks > MAX_BLOCKS) return "bad number of blocks";
    uint32_t total = 0;
    for (int i = 0;i < blocks;i++) {
        const uint8_t *e = h + TABLE_OFFSET + i * 4;
        uint32_t size = ((e[2] << 8) | e[3]) * 256;
        if (e[0] == 'G') {
            if (e[1] < 3 || e[1] > 7 || (size != 0x1800 && size != 0x2000)) return "bad GROM block";
        } else if (e[0] == 'C') {
            uint32_t n = size / BANK_SIZE;
            if (e[1] != 0 || size % BANK_SIZE != 0 || n < 1 || n > 64 || (n & (n - 1)) != 0) return "bad ROM block";
        } else return "unknown block";
        for (int j = 0;j < i;j++) {
            const uint8_t *f = h + TABLE_OFFSET + j * 4;
            if (f[0] == e[0] && f[1] == e[1]) return "a block twice";
        }
        total += size;
    }
    if (fileSize >= 0 && (uint32_t)fileSize != HEADER_SIZE + total) return "the file is the wrong length";
    if (titleOut != NULL) { memcpy(titleOut,h + 8,32);titleOut[32] = '\0'; }
    return NULL;
}

/**
 * @brief      Put a cartridge in from its header and its data (which it then owns).
 */
static void _Insert(const uint8_t *h,uint8_t *data,const char *newTitle) {
    image = data;
    for (int i = 0;i < h[5];i++) {
        const uint8_t *e = h + TABLE_OFFSET + i * 4;
        uint32_t size = ((e[2] << 8) | e[3]) * 256;
        if (e[0] == 'G') GROMSet(GROM_SYSTEM,e[1],data,(uint16_t)size);
        if (e[0] == 'C') { rom = data;banks = (int)(size / BANK_SIZE); }
        data += size;
    }
    hasRAM = (h[6] & FLAG_RAM) != 0;
    if (hasRAM) memset(ram,0,sizeof(ram));
    strncpy(title,newTitle,sizeof(title) - 1);title[sizeof(title) - 1] = '\0';
    CARTReset();
}

//
//      The file : on the storage, or in the runtime on the PC, if there is one of that name.
//
#ifdef RUNTIME
#include <sys/stat.h>
static FILE *pcFile = NULL;
#endif
static int32_t handle = -1;

static bool _OpenFile(const char *name) {
    #ifdef RUNTIME
    struct stat st;
    if (stat(name,&st) == 0 && S_ISREG(st.st_mode) && (pcFile = fopen(name,"rb")) != NULL) return true;
    #endif
    handle = STGIsAvailable() ? FSOpenMode((char *)name,FSMODE_READ) : -1;
    return handle >= 0;
}

static int32_t _ReadFile(uint8_t *data,int32_t size) {
    #ifdef RUNTIME
    if (pcFile != NULL) return fread(data,1,size,pcFile);
    #endif
    return FSRead(handle,data,size);
}

static void _CloseFile(void) {
    #ifdef RUNTIME
    if (pcFile != NULL) { fclose(pcFile);pcFile = NULL;return; }
    #endif
    FSClose(handle);
}

/**
 * @brief      Load a .ti8 file, taking out the cartridge that was in. The caller resets.
 *
 * @return     NULL if it loaded, else why not (then there is no cartridge).
 */
const char *CARTLoad(const char *fileName) {
    static uint8_t header[HEADER_SIZE];
    CARTRemove();
    if (!_OpenFile(fileName)) return "can't open the file";
    const char *error = NULL;
    char newTitle[33];
    if (_ReadFile(header,HEADER_SIZE) != HEADER_SIZE) error = "the file is too short";
    if (error == NULL) error = CARTCheckHeader(header,-1,newTitle);
    uint32_t total = 0;
    for (int i = 0;error == NULL && i < header[5];i++)
        total += ((header[TABLE_OFFSET + i * 4 + 2] << 8) | header[TABLE_OFFSET + i * 4 + 3]) * 256;
    uint8_t *data = NULL;
    if (error == NULL && (data = malloc(total)) == NULL) error = "no memory for it";
    if (error == NULL && _ReadFile(data,total) != (int32_t)total) error = "the file is too short";
    uint8_t extra;
    if (error == NULL && _ReadFile(&extra,1) > 0) error = "the file is too long";
    _CloseFile();
    if (error != NULL) { free(data);return error; }
    _Insert(header,data,newTitle[0] != '\0' ? newTitle : fileName);
    return NULL;
}

/**
 * @brief      The ROM space's handlers (ti8_memory.c calls them when the page table does not
 *             : bank switching, and $FF8000-$FF9FFF).
 */
void CARTInitialise(void) {
    MEMSetDevice(MEMD_CARTRIDGE,_Read,_Write);
}
