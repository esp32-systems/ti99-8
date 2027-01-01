// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ti8_image.c
//      Purpose :   The files on a 4A's disk image, ti99-8/dskN.dsk on the storage.
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      An image is the disk's sectors in order, 256 bytes each. Two byte numbers are high
//      byte first, but for a file's count of records.
//
//      Sector 0    the disk : $00 its name, $0A how many sectors, $0D "DSK", $38 a bit for
//                  each sector in use, the lowest bit first
//      Sector 1    the sectors that the files' descriptions are in, by name, then 0
//      A file      $00 its name, $0C flags, $0D records in a sector, $0E how many sectors,
//                  $10 how much of the last is used, $11 record length, $12 how many records,
//                  $1C where it is : three bytes for each piece, holding two 12 bit numbers,
//                  its first sector and the last sector of the file that it has
//
//      ti8_drive.c has files as TIFILES files, so they are turned into and out of those here.
//      The image is opened each time, as the p-System also writes to it, by sectors. One with
//      the p-System's own files on it (it has one file, PASCAL) isn't used here.
//
//      Bigger disks than 1600 sectors share each bit between several, and aren't done.
//
// *******************************************************************************************
// *******************************************************************************************

#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include "ti8_local.h"

#define SECTOR          (256)
#define TIFILES_HEADER  (128)
#define MAX_SECTORS     (1600)
#define MAX_FILES       (127)
#define FIRST_DATA      (34)                                                        // Before this is kept for descriptions.
#define PIECES          (0x1C)
#define MAX_PIECES      (76)
#define F_PROTECTED     (0x08)

static uint8_t disk[SECTOR],list[SECTOR],file[SECTOR];                              // Sector 0, sector 1, and a file's.
static int sectors;                                                                 // How many the disk has.

static int _Word(const uint8_t *p) { return (p[0] << 8) | p[1]; }
static void _SetWord(uint8_t *p,int n) { p[0] = n >> 8;p[1] = n & 0xFF; }

static bool _Get(int32_t h,int sector,uint8_t *data) {
    return sector < sectors && FSSeek(h,sector * SECTOR) >= 0 && FSRead(h,data,SECTOR) == SECTOR;
}

static bool _Put(int32_t h,int sector,const uint8_t *data) {
    return sector < sectors && FSSeek(h,sector * SECTOR) >= 0 && FSWrite(h,(void *)data,SECTOR) == SECTOR;
}

static bool _IsUsed(int s) { return (disk[0x38 + s / 8] >> (s & 7)) & 1; }

static void _Use(int s,bool used) {
    if (used) disk[0x38 + s / 8] |= 1 << (s & 7);
    else disk[0x38 + s / 8] &= ~(1 << (s & 7));
}

static int _FreeFrom(int s) {
    while (s < sectors && _IsUsed(s)) s++;
    return s;
}

/**
 * @brief      Open a drive's image, and read what is on it.
 *
 * @return     The handle, or -1 if it has none, or not one with files for BASIC.
 */
static int32_t _OpenImage(int drive) {
    char path[32];
    snprintf(path,sizeof(path),"software/ti99-8/dsk%d.dsk",drive);
    int32_t h = FSOpen(path);
    if (h < 0) return -1;
    sectors = 2;
    bool good = _Get(h,0,disk) && _Get(h,1,list) && memcmp(disk + 0x0D,"DSK",3) == 0;
    sectors = _Word(disk + 0x0A);
    good = good && sectors > 2 && sectors <= MAX_SECTORS;
    if (good && _Word(list) != 0 && _Get(h,_Word(list),file)) good = memcmp(file,"PASCAL    ",10) != 0;
    if (good) return h;
    FSClose(h);
    return -1;
}

static void _Pad(const char *name,uint8_t *padded) {
    memset(padded,' ',10);
    memcpy(padded,name,strnlen(name,10));
}

/**
 * @brief      Look for a file, reading its description.
 *
 * @param      at    Where it is in the list, or where it would go
 */
static bool _Look(int32_t h,const uint8_t *name,int *at) {
    int i = 0;
    for (;i < MAX_FILES && _Word(list + i * 2) != 0;i++) {
        if (!_Get(h,_Word(list + i * 2),file)) continue;
        const int c = memcmp(file,name,10);
        if (c == 0) { *at = i;return true; }
        if (c > 0) break;
    }
    *at = i;
    return false;
}

/**
 * @brief      The next piece of the file whose description is read.
 *
 * @param      n     Which piece
 * @param      done  How many of its sectors were before this
 * @param      first Where it starts
 *
 * @return     How many sectors there are in it, 0 if there are no more.
 */
static int _Piece(int n,int done,int *first) {
    if (n >= MAX_PIECES) return 0;
    const uint8_t *p = file + PIECES + n * 3;
    *first = p[0] | ((p[1] & 0x0F) << 8);
    const int last = (p[1] >> 4) | (p[2] << 4);
    if (*first == 0 || last < done || *first + last - done >= sectors) return 0;
    return last - done + 1;
}

static void _FreeFile(void) {
    int first,n,done = 0;
    const int size = _Word(file + 0x0E);
    for (int i = 0;done < size && (n = _Piece(i,done,&first)) > 0;i++,done += n)
        for (int s = 0;s < n;s++) _Use(first + s,false);
}

static void _HeaderFromFile(uint8_t *h) {
    memset(h,0,TIFILES_HEADER);
    memcpy(h,"\x07TIFILES",8);
    memcpy(h + 8,file + 0x0E,2);
    h[10] = file[0x0C];h[11] = file[0x0D];
    memcpy(h + 12,file + 0x10,4);
}

bool IMGIsThere(int drive) {
    const int32_t h = _OpenImage(drive);
    if (h >= 0) FSClose(h);
    return h >= 0;
}

/**
 * @brief      Read a file, as a TIFILES file.
 *
 * @return     It (malloc'd), or NULL.
 */
uint8_t *IMGRead(int drive,const char *name,int32_t *size) {
    const int32_t h = _OpenImage(drive);
    if (h < 0) return NULL;
    uint8_t padded[10],*data = NULL;
    int at,first,n,done = 0;
    _Pad(name,padded);
    if (_Look(h,padded,&at)) {
        const int count = _Word(file + 0x0E);
        if (count <= sectors) data = calloc(1,TIFILES_HEADER + count * SECTOR);
        if (data != NULL) {
            _HeaderFromFile(data);
            for (int i = 0;done < count && (n = _Piece(i,done,&first)) > 0;i++) {
                for (int s = 0;s < n && done < count;s++,done++) {
                    if (!_Get(h,first + s,data + TIFILES_HEADER + done * SECTOR)) { n = -1;break; }
                }
                if (n < 0) break;
            }
            if (done != count) { free(data);data = NULL; }                          // The disk is damaged.
            *size = TIFILES_HEADER + count * SECTOR;
        }
    }
    FSClose(h);
    return data;
}

/**
 * @brief      Write a TIFILES file, in place of any with that name. Nothing on the disk is
 *             changed if there isn't room.
 */
bool IMGWrite(int drive,const char *name,const uint8_t *data,int32_t size) {
    const int32_t h = _OpenImage(drive);
    if (h < 0) return false;
    uint8_t padded[10];
    int at,where;
    const int count = _Word(data + 8);
    _Pad(name,padded);
    const bool isOld = _Look(h,padded,&at);
    bool good = size >= TIFILES_HEADER + count * SECTOR;
    if (isOld) {
        good = good && (file[0x0C] & F_PROTECTED) == 0;
        where = _Word(list + at * 2);
        _FreeFile();
    } else {
        where = _FreeFrom(2);
        good = good && where < sectors && _Word(list + (MAX_FILES - 1) * 2) == 0;
        if (good) {
            _Use(where,true);
            memmove(list + at * 2 + 2,list + at * 2,(MAX_FILES - 1 - at) * 2);
            _SetWord(list + at * 2,where);
        }
    }
    memset(file,0,SECTOR);
    memcpy(file,padded,10);
    memcpy(file + 0x0E,data + 8,2);
    file[0x0C] = data[10];file[0x0D] = data[11];
    memcpy(file + 0x10,data + 12,4);

    int piece = -1,last = -2;                                                       // Find room for it all first.
    int16_t *map = malloc((count + 1) * sizeof(int16_t));
    good = good && map != NULL;
    for (int i = 0;i < count && good;i++) {
        int s = (last >= 0) ? _FreeFrom(last + 1) : _FreeFrom(FIRST_DATA);
        if (s >= sectors) s = _FreeFrom(FIRST_DATA);
        if (s >= sectors) s = _FreeFrom(2);
        if (s >= sectors) { good = false;break; }
        if (s != last + 1) piece++;
        if (piece >= MAX_PIECES) { good = false;break; }
        uint8_t *p = file + PIECES + piece * 3;
        if (s != last + 1) { p[0] = s & 0xFF;p[1] = s >> 8; }
        p[1] = (p[1] & 0x0F) | ((i & 0x0F) << 4);p[2] = i >> 4;
        _Use(s,true);map[i] = last = s;
    }
    for (int i = 0;i < count && good;i++) good = _Put(h,map[i],data + TIFILES_HEADER + i * SECTOR);
    good = good && _Put(h,where,file) && _Put(h,1,list) && _Put(h,0,disk);
    free(map);
    return FSClose(h) >= 0 && good;
}

bool IMGDelete(int drive,const char *name) {
    const int32_t h = _OpenImage(drive);
    if (h < 0) return false;
    uint8_t padded[10];
    int at;
    _Pad(name,padded);
    bool good = _Look(h,padded,&at) && (file[0x0C] & F_PROTECTED) == 0;
    if (good) {
        _FreeFile();
        _Use(_Word(list + at * 2),false);
        memmove(list + at * 2,list + at * 2 + 2,(MAX_FILES - at) * 2);
        good = _Put(h,1,list) && _Put(h,0,disk);
    }
    return FSClose(h) >= 0 && good;
}

/**
 * @brief      The name and TIFILES header of the disk's file n, for the catalogue.
 */
bool IMGEntry(int drive,int n,char *name,uint8_t *header) {
    const int32_t h = _OpenImage(drive);
    if (h < 0) return false;
    const int s = (n < MAX_FILES) ? _Word(list + n * 2) : 0;
    const bool good = s != 0 && _Get(h,s,file);
    FSClose(h);
    if (!good) return false;
    memcpy(name,file,10);name[10] = '\0';
    for (int i = 9;i >= 0 && name[i] == ' ';i--) name[i] = '\0';
    _HeaderFromFile(header);
    return true;
}
