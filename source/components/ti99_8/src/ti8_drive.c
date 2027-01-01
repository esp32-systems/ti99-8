// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ti8_drive.c
//      Purpose :   The disk drives on the Hexbus (an HX5102 as the DSR sees it) : DSK1-DSK4
//                  are directories on the storage, their files TIFILES files.
//      Date :      18th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Devices 101-104 are DSK1-DSK4 : the directories ti99-8/dsk1 - dsk4 on the storage
//      (made when first written to). Device 100 (DSK.<volume>.<file>) is DSK1. A file is
//      a TIFILES file (a 128 byte header, then the sectors as the TI disk format has them)
//      named as on the TI, so files can be swapped with other emulators.
//
//      If there is a 4A's disk image, ti99-8/dskN.dsk, with files for BASIC on it, the drive
//      is that instead (ti8_image.c). A file's path is made the same way, and _ReadFile,
//      _WriteFile and _DeleteFile see which it is.
//
//      The commands (the DSR's, documents/reference/rom-source/rom1/hexbus.asm) : a message has the device,
//      command, LUN, record number, buffer length and data ; the reply data and a status.
//
//      $00 Open        data : the record length (two bytes, low first, 0 for the file's
//                      own or 80), the attributes, the file name. Reply : the record
//                      length and a record number (0, or the count for append).
//                      Attributes : $C0 update, $80 output, $40 input, $00 append ;
//                      $20 relative, $10 fixed, $08 internal.
//      $01 Close       $02 Delete the open file (or $04 : not open)
//      $03 Read        the record (the record number for a relative file, else the next)
//      $04 Write       data : the record
//      $05 Restore     to the record number
//      $06 Delete      data : the file name
//      $0C Verify      data : a record to compare with the next
//      $0E Catalog     (OPEN "HEXBUS.CA.10n",INPUT,DISPLAY,FIXED 80 : the DSR opens it
//                      itself) : record n is a line of text about the drive's file n
//      $12 Read        a disk image's sectors (dskN.dsk), as the p-System reads them : data,
//                      the first sector and the count (two bytes each, low first) ; reply,
//                      the sectors (256 bytes each)
//      $13 Write       the same, data : the first sector, the count, then the sectors. (Not
//                      yet seen used : the form is guessed from $12's. With just 256 bytes of
//                      data, the record number is the sector.)
//      $19 Load        data : the file name ; reply : the program (no more than the buffer)
//      $1A Save        data : the file name, a zero, the program
//      $1B Save?       does the device save : yes
//      $1C Status      data : the file name ; reply : the home computer's status byte
//      $1D Verify      as Save, comparing
//      Anything else : $0D, not supported (the DSR then does without).
//
//      Errors (the DSR's table turns them into the console's) : $02 bad attributes,
//      $03 file not found, $04 not open, $06 device error, $07 end of file, $08 record too
//      long, $09 write protected, $0B no room, $0C buffer too small, $0D not supported.
//      The drive answers at once : a real HX5102 took its time.
//
// *******************************************************************************************
// *******************************************************************************************

#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <ctype.h>
#include "ti8_local.h"

#define OK              (0x00)
#define E_ATTRIBUTES    (0x02)
#define E_NOTFOUND      (0x03)
#define E_NOTOPEN       (0x04)
#define E_DEVICE        (0x06)
#define E_EOF           (0x07)
#define E_TOOLONG       (0x08)
#define E_PROTECTED     (0x09)
#define E_NOROOM        (0x0B)
#define E_BUFFER        (0x0C)
#define E_UNSUPPORTED   (0x0D)

#define A_ACCESS        (0xC0)                                                      // The open attributes.
#define A_UPDATE        (0xC0)
#define A_OUTPUT        (0x80)
#define A_INPUT         (0x40)
#define A_APPEND        (0x00)
#define A_RELATIVE      (0x20)                                                      // (The DSR's comments say
#define A_FIXED         (0x10)                                                      // sequential and display : the
#define A_INTERNAL      (0x08)                                                      // code sets them as here.)

#define T_PROGRAM       (0x01)                                                      // TIFILES flags.
#define T_INTERNAL      (0x02)
#define T_PROTECTED     (0x08)
#define T_VARIABLE      (0x80)

#define TIFILES_HEADER  (128)
#define SECTOR          (256)
#define MAX_OPEN        (8)
#define DRIVES          (4)

typedef struct _OpenFile {
    bool used,dirty;
    uint8_t device,lun,attributes;
    char path[FS_MAXFILENAMESIZE];                                                  // On the storage.
    uint8_t flags,length;                                                           // TIFILES flags, record length.
    uint8_t *records;                                                               // count records of 256 bytes,
    uint8_t *lengths;                                                               // and their lengths.
    int count,capacity,position;
} OPENFILE;

static OPENFILE files[MAX_OPEN];

// *******************************************************************************************
//
//                                      Names
//
// *******************************************************************************************

//
//      The drive (1-4) of a device code, 0 if it is not one.
//
static int _Drive(uint8_t device) {
    if (device == 100) return 1;
    return (device >= 101 && device <= 100 + DRIVES) ? device - 100 : 0;
}

//
//      A file's path on the storage, from its TI name (data, length) : false if bad. DSK.'s
//      volume name (before the last '.') is left out.
//
static bool _Path(int drive,const uint8_t *name,int length,char *path) {
    const uint8_t *dot = NULL;
    for (int i = 0;i < length;i++) if (name[i] == '.') dot = name + i;
    if (dot != NULL) { length -= (dot + 1 - name);name = dot + 1; }
    while (length > 0 && name[length-1] == ' ') length--;
    if (length < 1 || length > 10) return false;
    char leaf[11];
    for (int i = 0;i < length;i++) {
        uint8_t c = name[i];
        if (c <= ' ' || c >= 0x7F) return false;
        if (strchr("/\\:*?\"<>|",c) != NULL && !IMGIsThere(drive)) return false;    // (A TI disk can have those.)
        leaf[i] = (char)c;
    }
    leaf[length] = '\0';
    snprintf(path,FS_MAXFILENAMESIZE,"software/ti99-8/dsk%d/%s",drive,leaf);
    return true;
}

//
//      Make the drive's directory (and ti99_8) if it is not there.
//
static void _MakeDirectory(int drive) {
    char path[32];
    if (IMGIsThere(drive)) return;
    FSCreateDirectory("software");FSCreateDirectory("software/ti99-8");
    snprintf(path,sizeof(path),"software/ti99-8/dsk%d",drive);
    FSCreateDirectory(path);
}

// *******************************************************************************************
//
//                                  Whole files (TIFILES)
//
// *******************************************************************************************

//
//      A path's drive if that is a disk image, else 0. The name on it is after LEAF.
//
#define LEAF            (21)                                                        // "software/ti99-8/dskN/"

static int _ImageDrive(const char *path) {
    const int drive = path[LEAF - 2] - '0';
    return IMGIsThere(drive) ? drive : 0;
}

//
//      Read a whole file : its bytes (malloc'd) and length, or NULL.
//
static uint8_t *_ReadFile(const char *path,int32_t *size) {
    const int image = _ImageDrive(path);
    if (image != 0) return IMGRead(image,path + LEAF,size);
    int32_t h = FSOpen((char *)path);
    if (h < 0) return NULL;
    int32_t capacity = 4096,used = 0,n;
    uint8_t *data = malloc(capacity);
    while (data != NULL) {
        n = FSRead(h,data + used,capacity - used);
        if (n <= 0) break;
        used += n;
        if (used == capacity) {
            uint8_t *bigger = realloc(data,capacity *= 2);
            if (bigger == NULL) { free(data);data = NULL; } else data = bigger;
        }
    }
    FSClose(h);
    *size = used;
    return data;
}

//
//      Write a whole file : false if it could not be.
//
static bool _WriteFile(const char *path,const uint8_t *data,int32_t size) {
    const int image = _ImageDrive(path);
    if (image != 0) return IMGWrite(image,path + LEAF,data,size);
    if (FSCreate((char *)path) < 0) return false;
    int32_t h = FSOpen((char *)path);
    if (h < 0) return false;
    bool good = FSWrite(h,(void *)data,size) == size;
    return FSClose(h) >= 0 && good;
}

static bool _DeleteFile(const char *path) {
    const int image = _ImageDrive(path);
    return (image != 0) ? IMGDelete(image,path + LEAF) : FSDelete((char *)path) >= 0;
}

//
//      A TIFILES header.
//
static void _Header(uint8_t *h,int sectors,uint8_t flags,uint8_t perSector,uint8_t eof,uint8_t length,int records) {
    memset(h,0,TIFILES_HEADER);
    memcpy(h,"\x07TIFILES",8);
    h[8] = sectors >> 8;h[9] = sectors & 0xFF;
    h[10] = flags;h[11] = perSector;h[12] = eof;h[13] = length;
    h[14] = records & 0xFF;h[15] = records >> 8;                                    // (Low byte first.)
}

//
//      Is it a TIFILES file : its header, else NULL.
//
static const uint8_t *_IsTIFILES(const uint8_t *data,int32_t size) {
    return (size >= TIFILES_HEADER && memcmp(data,"\x07TIFILES",8) == 0) ? data : NULL;
}

// *******************************************************************************************
//
//                                      Open files
//
// *******************************************************************************************

static OPENFILE *_Find(uint8_t device,uint8_t lun) {
    for (int i = 0;i < MAX_OPEN;i++)
        if (files[i].used && files[i].device == device && files[i].lun == lun) return files + i;
    return NULL;
}

static void _Free(OPENFILE *f) {
    free(f->records);free(f->lengths);
    memset(f,0,sizeof(*f));
}

//
//      Room for record n (records past the end made empty).
//
static bool _Room(OPENFILE *f,int n) {
    if (n >= 0x8000) return false;
    if (n >= f->capacity) {
        int capacity = f->capacity ? f->capacity : 16;
        while (capacity <= n) capacity *= 2;
        uint8_t *r = realloc(f->records,(size_t)capacity * SECTOR),*l = realloc(f->lengths,capacity);
        if (r != NULL) f->records = r;
        if (l != NULL) f->lengths = l;
        if (r == NULL || l == NULL) return false;
        f->capacity = capacity;
    }
    while (f->count <= n) {
        memset(f->records + (size_t)f->count * SECTOR,0,SECTOR);
        f->lengths[f->count] = (f->flags & T_VARIABLE) ? 0 : f->length;
        f->count++;
    }
    return true;
}

//
//      The records of a TIFILES data file into an open file.
//
static bool _Unpack(OPENFILE *f,const uint8_t *h,const uint8_t *body,int32_t bodySize) {
    int sectors = (h[8] << 8) | h[9];
    if ((int32_t)sectors * SECTOR > bodySize) sectors = bodySize / SECTOR;
    if (f->flags & T_VARIABLE) {
        for (int s = 0;s < sectors;s++) {
            const uint8_t *p = body + s * SECTOR;
            int i = 0;
            while (i < SECTOR && p[i] != 0xFF) {
                int n = p[i];
                if (i + 1 + n > SECTOR || !_Room(f,f->count)) return false;
                memcpy(f->records + (size_t)(f->count - 1) * SECTOR,p + i + 1,n);
                f->lengths[f->count - 1] = n;
                i += 1 + n;
            }
        }
    } else {
        int perSector = f->length ? SECTOR / f->length : 0;
        int records = h[14] | (h[15] << 8);
        if (perSector == 0) return false;
        if (records > sectors * perSector) records = sectors * perSector;
        for (int r = 0;r < records;r++) {
            if (!_Room(f,r)) return false;
            memcpy(f->records + (size_t)r * SECTOR,body + (r / perSector) * SECTOR + (r % perSector) * f->length,f->length);
        }
    }
    return true;
}

//
//      Write an open file back, as TIFILES.
//
static bool _Pack(OPENFILE *f) {
    int perSector = (f->flags & T_VARIABLE) ? 255 / (f->length + 1) : SECTOR / f->length;
    if (perSector < 1) perSector = 1;
    size_t room = TIFILES_HEADER + (size_t)(f->count + 1) * SECTOR;
    uint8_t *out = calloc(1,room);
    if (out == NULL) return false;
    uint8_t *body = out + TIFILES_HEADER;
    int sectors = 0,eof = 0;
    if (f->flags & T_VARIABLE) {
        int used = 0;
        for (int r = 0;r < f->count;r++) {
            int n = f->lengths[r];
            if (sectors == 0 || used + 1 + n > SECTOR - 1) {                        // A new sector (the old one ended).
                if (sectors > 0) body[(sectors - 1) * SECTOR + used] = 0xFF;
                sectors++;used = 0;
            }
            uint8_t *p = body + (sectors - 1) * SECTOR + used;
            p[0] = n;memcpy(p + 1,f->records + (size_t)r * SECTOR,n);
            used += 1 + n;
        }
        if (sectors > 0) { body[(sectors - 1) * SECTOR + used] = 0xFF;eof = used; }
        _Header(out,sectors,f->flags,perSector,eof,f->length,sectors);
    } else {
        for (int r = 0;r < f->count;r++)
            memcpy(body + (r / perSector) * SECTOR + (r % perSector) * f->length,f->records + (size_t)r * SECTOR,f->length);
        sectors = (f->count + perSector - 1) / perSector;
        _Header(out,sectors,f->flags,perSector,0,f->length,f->count);
    }
    bool good = _WriteFile(f->path,out,TIFILES_HEADER + sectors * SECTOR);
    free(out);
    return good;
}

// *******************************************************************************************
//
//                                      The commands
//
// *******************************************************************************************

static int _Open(const HEXMESSAGE *m,int drive,uint8_t *reply,uint16_t *length) {
    if (m->dataLength < 4) return E_ATTRIBUTES;
    uint16_t lrl = m->data[0] | (m->data[1] << 8);
    uint8_t attributes = m->data[2];
    OPENFILE *f = _Find(m->device,m->lun);
    if (f != NULL) _Free(f);                                                        // (Its LUN : the DSR closed it.)
    for (int i = 0;i < MAX_OPEN && f == NULL;i++) if (!files[i].used) f = files + i;
    if (f == NULL) return E_NOROOM;
    memset(f,0,sizeof(*f));
    if (!_Path(drive,m->data + 3,m->dataLength - 3,f->path)) return E_NOTFOUND;
    if (lrl > 255) return E_ATTRIBUTES;
    uint8_t access = attributes & A_ACCESS;
    uint8_t wanted = ((attributes & A_FIXED) ? 0 : T_VARIABLE) | ((attributes & A_INTERNAL) ? T_INTERNAL : 0);
    int32_t size;
    uint8_t *data = (access == A_OUTPUT) ? NULL : _ReadFile(f->path,&size);         // Output : a new file.
    if (data != NULL) {
        const uint8_t *h = _IsTIFILES(data,size);
        if (h == NULL || (h[10] & T_PROGRAM) || (h[10] & (T_VARIABLE | T_INTERNAL)) != wanted ||
                (lrl != 0 && lrl != h[13])) { free(data);return E_ATTRIBUTES; }
        if ((h[10] & T_PROTECTED) && access != A_INPUT) { free(data);return E_PROTECTED; }
        f->flags = h[10];f->length = h[13];
        bool good = _Unpack(f,h,data + TIFILES_HEADER,size - TIFILES_HEADER);
        free(data);
        if (!good) { _Free(f);return E_DEVICE; }
    } else {
        if (access == A_INPUT) return E_NOTFOUND;
        f->flags = wanted;f->length = lrl ? lrl : 80;
        f->dirty = true;                                                            // (Made, even if not written to.)
        _MakeDirectory(drive);
    }
    f->used = true;f->device = m->device;f->lun = m->lun;f->attributes = attributes;
    f->position = (access == A_APPEND) ? f->count : 0;
    reply[0] = f->length;reply[1] = 0;
    reply[2] = f->position & 0xFF;reply[3] = f->position >> 8;
    *length = 4;
    return OK;
}

static int _Close(const HEXMESSAGE *m) {
    OPENFILE *f = _Find(m->device,m->lun);
    if (f == NULL) return E_NOTOPEN;
    bool good = !f->dirty || _Pack(f);
    _Free(f);
    return good ? OK : E_DEVICE;
}

//
//      The record a read or write is at : the record number (relative) or the next.
//
static int _Record(OPENFILE *f,const HEXMESSAGE *m) {
    return (f->attributes & A_RELATIVE) ? m->record : f->position;
}

static int _Read(const HEXMESSAGE *m,uint8_t *reply,uint16_t *length) {
    OPENFILE *f = _Find(m->device,m->lun);
    if (f == NULL) return E_NOTOPEN;
    if ((f->attributes & A_ACCESS) == A_OUTPUT || (f->attributes & A_ACCESS) == A_APPEND) return E_UNSUPPORTED;
    int r = _Record(f,m);
    if (r >= f->count) return E_EOF;
    int n = f->lengths[r];
    if (n > m->bufferLength) return E_BUFFER;
    memcpy(reply,f->records + (size_t)r * SECTOR,n);
    *length = n;
    f->position = r + 1;
    return OK;
}

static int _Write(const HEXMESSAGE *m) {
    OPENFILE *f = _Find(m->device,m->lun);
    if (f == NULL) return E_NOTOPEN;
    if ((f->attributes & A_ACCESS) == A_INPUT) return E_UNSUPPORTED;
    if (m->dataLength > f->length) return E_TOOLONG;
    int r = _Record(f,m);
    if (!_Room(f,r)) return E_NOROOM;
    uint8_t *p = f->records + (size_t)r * SECTOR;
    memset(p,0,SECTOR);
    memcpy(p,m->data,m->dataLength);
    f->lengths[r] = (f->flags & T_VARIABLE) ? m->dataLength : f->length;
    f->position = r + 1;f->dirty = true;
    return OK;
}

static int _Verify(const HEXMESSAGE *m) {
    OPENFILE *f = _Find(m->device,m->lun);
    if (f == NULL) return E_NOTOPEN;
    int r = _Record(f,m);
    if (r >= f->count) return E_EOF;
    f->position = r + 1;
    return (memcmp(f->records + (size_t)r * SECTOR,m->data,m->dataLength) == 0) ? OK : E_DEVICE;
}

static int _Restore(const HEXMESSAGE *m) {
    OPENFILE *f = _Find(m->device,m->lun);
    if (f == NULL) return E_NOTOPEN;
    f->position = m->record;
    return OK;
}

static int _DeleteOpen(const HEXMESSAGE *m) {
    OPENFILE *f = _Find(m->device,m->lun);
    if (f == NULL) return E_NOTOPEN;
    char path[FS_MAXFILENAMESIZE];
    strcpy(path,f->path);
    _Free(f);
    _DeleteFile(path);
    return OK;
}

static int _Delete(const HEXMESSAGE *m,int drive) {
    char path[FS_MAXFILENAMESIZE];
    if (!_Path(drive,m->data,m->dataLength,path)) return E_NOTFOUND;
    int32_t size;
    uint8_t *data = _ReadFile(path,&size);
    if (data == NULL) return E_NOTFOUND;
    const uint8_t *h = _IsTIFILES(data,size);
    bool protect = h != NULL && (h[10] & T_PROTECTED);
    free(data);
    if (protect) return E_PROTECTED;
    return _DeleteFile(path) ? OK : E_DEVICE;
}

//
//      Load : the program, if it fits the buffer.
//
static int _Load(const HEXMESSAGE *m,int drive,uint8_t *reply,uint16_t *length) {
    char path[FS_MAXFILENAMESIZE];
    if (!_Path(drive,m->data,m->dataLength,path)) return E_NOTFOUND;
    int32_t size;
    uint8_t *data = _ReadFile(path,&size);
    if (data == NULL) return E_NOTFOUND;
    const uint8_t *h = _IsTIFILES(data,size);
    if (h == NULL || (h[10] & T_PROGRAM) == 0) { free(data);return E_ATTRIBUTES; }
    int sectors = (h[8] << 8) | h[9];
    int32_t bytes = sectors * SECTOR - (h[12] ? SECTOR - h[12] : 0);                 // The last sector's used bytes.
    if (bytes > size - TIFILES_HEADER) bytes = size - TIFILES_HEADER;
    if (bytes < 0) bytes = 0;
    if (bytes > m->bufferLength) { free(data);return E_BUFFER; }
    memcpy(reply,data + TIFILES_HEADER,bytes);
    *length = (uint16_t)bytes;
    free(data);
    return OK;
}

//
//      Save (or verify) : the file name, a zero, the program.
//
static int _Save(const HEXMESSAGE *m,int drive,bool verify) {
    int n = 0;
    while (n < m->dataLength && m->data[n] != 0) n++;
    if (n >= m->dataLength) return E_ATTRIBUTES;
    char path[FS_MAXFILENAMESIZE];
    if (!_Path(drive,m->data,n,path)) return E_NOTFOUND;
    const uint8_t *program = m->data + n + 1;
    int32_t bytes = m->dataLength - n - 1;
    int32_t size;
    uint8_t *old = _ReadFile(path,&size);
    if (verify) {
        bool same = old != NULL && size >= TIFILES_HEADER + bytes && memcmp(old + TIFILES_HEADER,program,bytes) == 0;
        free(old);
        return same ? OK : E_DEVICE;
    }
    if (old != NULL) {
        const uint8_t *h = _IsTIFILES(old,size);
        bool protect = h != NULL && (h[10] & T_PROTECTED);
        free(old);
        if (protect) return E_PROTECTED;
    }
    int sectors = (bytes + SECTOR - 1) / SECTOR;
    uint8_t *out = calloc(1,TIFILES_HEADER + (size_t)sectors * SECTOR);
    if (out == NULL) return E_DEVICE;
    _Header(out,sectors,T_PROGRAM,0,bytes % SECTOR,0,0);
    memcpy(out + TIFILES_HEADER,program,bytes);
    _MakeDirectory(drive);
    bool good = _WriteFile(path,out,TIFILES_HEADER + sectors * SECTOR);
    free(out);
    return good ? OK : E_NOROOM;
}

//
//      The home computer's status byte for a file : $80 none, $40 protected, $10 internal,
//      $08 program, $04 variable, $01 at its end (open).
//
static int _Status(const HEXMESSAGE *m,int drive,uint8_t *reply,uint16_t *length) {
    uint8_t s = 0,flags = 0;
    char path[FS_MAXFILENAMESIZE];
    bool named = _Path(drive,m->data,m->dataLength,path);
    OPENFILE *f = _Find(m->device,m->lun);
    for (int i = 0;i < MAX_OPEN && f == NULL && named;i++)                          // (The DSR sends it before it has
        if (files[i].used && strcmp(files[i].path,path) == 0) f = files + i;        // the LUN : the open file by name.)
    if (f != NULL) {
        flags = f->flags;
        if (f->position >= f->count) s |= 0x01;
    } else {
        int32_t size;
        uint8_t *data = named ? _ReadFile(path,&size) : NULL;
        const uint8_t *h = data ? _IsTIFILES(data,size) : NULL;
        if (h == NULL) s = 0x80; else flags = h[10];
        free(data);
    }
    if (flags & T_PROTECTED) s |= 0x40;
    if (flags & T_INTERNAL) s |= 0x10;
    if (flags & T_PROGRAM) s |= 0x08;
    if (flags & T_VARIABLE) s |= 0x04;
    reply[0] = s;*length = 1;
    return OK;
}

//
//      A line of the catalog, "NAME       TYPE      SIZE" (h : its TIFILES header or NULL).
//
static int _Line(const HEXMESSAGE *m,const char *name,const uint8_t *h,uint8_t *reply,uint16_t *length) {
    char type[12] = "?",line[64];
    int sectors = h ? ((h[8] << 8) | h[9]) + 1 : 0;
    if (h != NULL) {
        if (h[10] & T_PROGRAM) strcpy(type,"PROGRAM");
        else snprintf(type,sizeof(type),"%s/%s %d",(h[10] & T_INTERNAL) ? "INT" : "DIS",(h[10] & T_VARIABLE) ? "VAR" : "FIX",h[13]);
    }
    snprintf(line,sizeof(line),"%-10.10s %-11s%4d%s",name,type,sectors,(h && (h[10] & T_PROTECTED)) ? " P" : "");
    int n = (int)strlen(line);
    if (n > m->bufferLength) n = m->bufferLength;
    memcpy(reply,line,n);*length = (uint16_t)n;
    return OK;
}

//
//      Catalog : record n is file n's line.
//
static int _Catalog(const HEXMESSAGE *m,int drive,uint8_t *reply,uint16_t *length) {
    char path[32];
    if (IMGIsThere(drive)) {
        char name[11];
        uint8_t header[TIFILES_HEADER];
        return IMGEntry(drive,m->record,name,header) ? _Line(m,name,header,reply,length) : E_EOF;
    }
    snprintf(path,sizeof(path),"software/ti99-8/dsk%d",drive);
    int32_t d = FSOpenDirectory(path);
    if (d < 0) return E_EOF;
    int want = m->record,n = 0;                                                     // (The DSR counts the records.)
    FSOBJECTINFO info;
    int32_t e;
    int answer = E_EOF;
    while ((e = FSReadDirectory(d,&info)) == 0 || e == FSERR_BADNAME) {
        if (e != 0 || info.isDirectory || info.name[0] == '.') continue;
        if (n++ != want) continue;
        char file[FS_MAXFILENAMESIZE + 40];
        snprintf(file,sizeof(file),"%s/%s",path,info.name);
        int32_t size;
        uint8_t *data = _ReadFile(file,&size);
        answer = _Line(m,info.name,data ? _IsTIFILES(data,size) : NULL,reply,length);
        free(data);
        break;
    }
    FSCloseDirectory(d);
    return answer;
}

//
//      Sectors of the drive's disk image (ti99-8/dskN.dsk) : $12 reads, $13 writes.
//
static int _Sectors(const HEXMESSAGE *m,int drive,bool write,uint8_t *reply,uint16_t *length) {
    char path[32];
    snprintf(path,sizeof(path),"software/ti99-8/dsk%d.dsk",drive);
    uint32_t sector = m->record,count = 1;
    const uint8_t *data = m->data;
    if (m->dataLength >= 4 && !(write && m->dataLength == SECTOR)) {               // The sector and count given.
        sector = m->data[0] | (m->data[1] << 8);count = m->data[2] | (m->data[3] << 8);
        data += 4;
    }
    if (count == 0) return OK;
    if (write && (uint32_t)(m->data + m->dataLength - data) < count * SECTOR) return E_BUFFER;
    if (!write && m->bufferLength < count * SECTOR) return E_BUFFER;
    int32_t h = FSOpen(path);
    if (h < 0) return E_NOTFOUND;
    int result = OK;
    if (FSSeek(h,sector * SECTOR) < 0) result = E_DEVICE;
    else if (write) {
        if (FSWrite(h,(void *)data,count * SECTOR) != (int32_t)(count * SECTOR)) result = E_DEVICE;
    } else {
        if (FSRead(h,reply,count * SECTOR) != (int32_t)(count * SECTOR)) result = E_DEVICE;
        else *length = (uint16_t)(count * SECTOR);
    }
    FSClose(h);
    return result;
}

/**
 * @brief      A message on the Hexbus : if it is for a drive, do it.
 *
 * @param      m       The message
 * @param      reply   Its reply's data (up to 64K)
 * @param      length  The reply's data length
 *
 * @return     The status byte, or -1 if no drive has that device code.
 */
int DRVMessage(const HEXMESSAGE *m,uint8_t *reply,uint16_t *length) {
    int drive = _Drive(m->device);
    if (drive == 0) return -1;
    *length = 0;
    switch (m->command) {
        case 0x00: return _Open(m,drive,reply,length);
        case 0x01: return _Close(m);
        case 0x02: return _DeleteOpen(m);
        case 0x03: return _Read(m,reply,length);
        case 0x04: return _Write(m);
        case 0x05: return _Restore(m);
        case 0x06: return _Delete(m,drive);
        case 0x0C: return _Verify(m);
        case 0x0E: return _Catalog(m,drive,reply,length);
        case 0x12: return _Sectors(m,drive,false,reply,length);
        case 0x13: return _Sectors(m,drive,true,reply,length);
        case 0x19: return _Load(m,drive,reply,length);
        case 0x1A: return _Save(m,drive,false);
        case 0x1B: return OK;
        case 0x1C: return _Status(m,drive,reply,length);
        case 0x1D: return _Save(m,drive,true);
    }
    return E_UNSUPPORTED;
}

void DRVInitialise(void) {
    memset(files,0,sizeof(files));
}

/**
 * @brief      A reset : open files are written back and closed.
 */
void DRVReset(void) {
    for (int i = 0;i < MAX_OPEN;i++) {
        if (!files[i].used) continue;
        if (files[i].dirty) _Pack(files + i);
        _Free(files + i);
    }
}
