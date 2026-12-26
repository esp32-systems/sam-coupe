// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      sam_disk.c
//      Purpose :   The two WD1772s, and the disks' files
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Each drive has a controller of its own, at $E0 and $F0. Bit 2 of the port is the side. Nothing interrupts : the Z80 looks at
//      the status for each byte.
//
//      Disks are double density : 80 tracks of two sides, with 10 sectors of 512 bytes, numbered from 1. The files, whatever they
//      are called :
//
//          MGT         Only the sectors : each track's side 0, then its side 1 (.dsk .mgt)
//          SAD         "Aley's disk backup", then sides, tracks, sectors and the size of one in 64s. All of side 0 is first
//          EDSK        "EXTENDED CPC DSK" : each sector with what its ID says. Only read
//          SDF         6K for each track, side 0's first : how many sectors, then for each the status of reading its ID and its
//                      data, its ID with the CRC, and its data. Nothing says what it is but its size and first ID. Only read
//

#include <stdlib.h>
#include <string.h>
#include "common_module.h"
#include "storage_module.h"
#include "sam_module.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

#define TRACK_SIZE      (6250)
#define SECTORS         (10)
#define SECTOR_SIZE     (512)
#define MOST_DATA       (2 * 1024 * 1024)
#define SAVE_FRAMES     (50)                                                        // After it is quiet
#define SAD_HEADER      (22)
#define EDSK_HEADER     (0x100)
#define SDF_TRACK       (0x1800)
#define SDF_BAD         (0x08)                                                      // The WD1772's status
#define SDF_NOT_FOUND   (0x10)
#define SDF_DELETED     (0x20)

typedef struct {
    bool isSAD,isReadOnly;
    int header,sectors,size;                                                        // On each track, and each one's size
} LAYOUT;

static char where[SAM_DRIVES][FS_MAXFILENAMESIZE+1];
static LAYOUT layout[SAM_DRIVES];

const char *DSKWhere(int drive) { return where[drive]; }
bool DSKIsBusy(void) { return FDCIsBusy(&sam.fdc[0]) || FDCIsBusy(&sam.fdc[1]); }

static void *_Allocate(int size) {
    #ifdef RUNTIME
    return calloc(1,size);
    #else
    return heap_caps_calloc(1,size,MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    #endif
}

// *******************************************************************************************
//
//                                          Tracks
//
// *******************************************************************************************

typedef struct { uint8_t id[4];const uint8_t *data;int size;bool isBad,isDeleted; } SECTOR;

static uint8_t *_Fill(uint8_t *p,uint8_t d,int count) { memset(p,d,count);return p + count; }

static uint8_t *_EndBlock(const uint8_t *from,uint8_t *p,bool isBad) {              // Its CRC, from its mark
    uint16_t crc = isBad ? 0 : 0xFFFF;
    for (;from < p;from++) {
        crc ^= *from << 8;
        for (int i = 0;i < 8;i++) crc = (crc & 0x8000) ? (crc << 1) ^ 0x1021 : crc << 1;
    }
    *p++ = crc >> 8;*p++ = crc;
    return p;
}

/**
 * @brief      Make a track, with the gaps that fit.
 */
static void _MakeTrack(uint8_t *to,const SECTOR *s,int count) {
    int used = 0;
    for (int i = 0;i < count;i++) used += 12 + 10 + 22 + 12 + 4 + s[i].size + 2;
    int gap = (count == 0) ? 0 : (TRACK_SIZE - 32 - used) / count;
    if (gap > 54) gap = 54;
    uint8_t *p = _Fill(to,0x4E,32),*from,*end = to + TRACK_SIZE;
    for (int i = 0;i < count && gap >= 1;i++,s++) {
        if (p + 62 + s->size + gap > end) break;
        p = _Fill(p,0,12);from = p;p = _Fill(p,0xA1,3);
        *p++ = 0xFE;memcpy(p,s->id,4);
        p = _EndBlock(from,p + 4,false);
        p = _Fill(p,0x4E,22);p = _Fill(p,0,12);from = p;p = _Fill(p,0xA1,3);
        *p++ = s->isDeleted ? 0xF8 : 0xFB;memcpy(p,s->data,s->size);
        p = _EndBlock(from,p + s->size,s->isBad);
        p = _Fill(p,0x4E,gap);
    }
    _Fill(p,0x4E,end - p);
}

static void _TakeTrack(uint8_t *sectors,const uint8_t *b,const LAYOUT *l) {         // Get the sectors back
    int sector = 0;
    for (int i = 0;i + 7 < TRACK_SIZE;i++) {
        if (b[i] != 0xA1 || b[i + 1] != 0xA1 || b[i + 2] != 0xA1) continue;
        if (b[i + 3] == 0xFE) { sector = b[i + 6];i += 7; }
        else if ((b[i + 3] == 0xFB || b[i + 3] == 0xF8) && sector >= 1 && sector <= l->sectors && i + 4 + l->size <= TRACK_SIZE) {
            memcpy(sectors + (sector - 1) * l->size,b + i + 4,l->size);
            i += 3 + l->size;sector = 0;
        }
    }
}

// *******************************************************************************************
//
//                                         The files
//
// *******************************************************************************************

static uint8_t *_Track(const FDCDISK *d,int track,int side) { return d->data + (side * d->tracks + track) * TRACK_SIZE; }

static int _Where(const LAYOUT *l,const FDCDISK *d,int track,int side) {            // A track, in the file
    const int n = l->isSAD ? side * d->tracks + track : track * d->sides + side;
    return l->header + n * l->sectors * l->size;
}

static void _Save(int drive) {
    FDCDISK *d = &sam.fdc[drive].disk[0];
    const LAYOUT *l = &layout[drive];
    if (d->data == NULL || l->isReadOnly) return;
    bool isChanged = false,ok = true;
    for (int i = 0;i < d->tracks * d->sides;i++) isChanged |= d->isChanged[i % d->sides][i / d->sides];
    if (!isChanged) return;
    const int size = l->sectors * l->size;
    uint8_t *data = _Allocate(size);
    const int32_t h = (data == NULL) ? -1 : FSOpenMode(where[drive],FSMODE_READ | FSMODE_WRITE);
    for (int i = 0;i < d->tracks * d->sides && h >= 0 && ok;i++) {
        const int track = i / d->sides,side = i % d->sides;
        if (!d->isChanged[side][track]) continue;
        memset(data,0,size);
        _TakeTrack(data,_Track(d,track,side),l);
        ok = FSSeek(h,_Where(l,d,track,side)) >= 0 && FSWrite(h,data,size) == size;
    }
    if (h >= 0) FSClose(h);
    free(data);
    if (h < 0 || !ok) { LOG("Can't write to %s",where[drive]);d->isProtected = true; }
    memset(d->isChanged,0,sizeof(d->isChanged));
}

/**
 * @brief      An EDSK : a table of each track's size, in 256s, then for each a header with its sectors' IDs, and them.
 */
static bool _ReadEDSK(FDCDISK *d,const uint8_t *data,int size) {
    static SECTOR s[32];
    const uint8_t *p = data + EDSK_HEADER,*end = data + size;
    for (int i = 0;i < d->tracks * d->sides;i++) {
        const int length = data[0x34 + i] * 256;
        int count = 0;
        if (length != 0 && p + 0x100 <= end) {
            const uint8_t *from = p + 0x100;
            count = p[0x15];
            if (count > 29) return false;
            for (int n = 0;n < count;n++) {
                const uint8_t *e = p + 0x18 + n * 8;
                memcpy(s[n].id,e,4);
                s[n].size = 128 << (e[3] & 7);s[n].data = from;
                s[n].isBad = (e[4] & 0x20) != 0;s[n].isDeleted = (e[5] & 0x40) != 0;
                from += e[6] | (e[7] << 8);
                if (from > end || s[n].data + s[n].size > end) { count = n;break; }
            }
        }
        _MakeTrack(_Track(d,i / d->sides,i % d->sides),s,count);
        p += length;
    }
    return true;
}

static bool _IsSDF(const uint8_t *data,int size) {
    static const uint8_t first[] = { 0,0,1 };                                       // The ID that the ROM starts from
    return size > SDF_TRACK && size % (SDF_TRACK * 2) == 0 && data[0] >= 1 && data[0] <= 29 && memcmp(data + 3,first,3) == 0 && data[6] <= 3 &&
           data[7] == 0xCA && data[8] == 0x6F;
}

static void _ReadSDF(FDCDISK *d,const uint8_t *data) {
    static SECTOR s[32];
    for (int i = 0;i < d->tracks * d->sides;i++) {
        const uint8_t *p = data + i * SDF_TRACK,*end = p + SDF_TRACK;
        const int all = *p++;
        int count = 0;
        for (int n = 0;n < all && n < 29 && p + 8 <= end;n++) {
            const uint8_t idStatus = p[0],status = p[1];
            SECTOR *t = &s[count];
            memcpy(t->id,p + 2,4);p += 8;
            if (idStatus != 0 || (status & SDF_NOT_FOUND)) continue;                // Its ID can't be read, or it has no data.
            t->size = 128 << (t->id[3] & 3);t->data = p;t->isBad = (status & SDF_BAD) != 0;t->isDeleted = (status & SDF_DELETED) != 0;
            p += t->size;
            if (p <= end) count++;
        }
        _MakeTrack(_Track(d,i % d->tracks,i / d->tracks),s,count);
    }
}

/**
 * @brief      Make an empty disk's file. Its directory is all zeros, which is what the SAM has on one that is formatted.
 */
bool DSKCreate(const char *name) {
    enum { SIZE = 819200,PART = 4096 };                                             // 80 tracks, both sides, 10 sectors of 512
    static const uint8_t nothing[PART];
    const int32_t h = STGIsAvailable() ? FSOpenMode((char *)name,FSMODE_CREATE | FSMODE_WRITE) : -1;
    bool ok = h >= 0;
    for (int i = 0;i < SIZE / PART && ok;i++) ok = FSWrite(h,(uint8_t *)nothing,PART) == PART;
    if (h >= 0) ok = FSClose(h) >= 0 && ok;
    return ok;
}

bool DSKInsertData(int drive,const char *name,const uint8_t *data,int size) {
    FDC *f = &sam.fdc[drive];
    FDCDISK new = { NULL };
    LAYOUT l = { .sectors = SECTORS,.size = SECTOR_SIZE };
    if (name[0] != '\0') {
        const bool isEDSK = size > EDSK_HEADER && memcmp(data,"EXTENDED",8) == 0,isSDF = _IsSDF(data,size);
        new.sides = 2;
        if (isEDSK) { new.tracks = data[0x30];new.sides = data[0x31];l.isReadOnly = true; }
        else if (isSDF) { new.tracks = size / (SDF_TRACK * 2);l.isReadOnly = true; }
        else if (size > SAD_HEADER && memcmp(data,"Aley's disk backup",18) == 0) {
            l.isSAD = true;l.header = SAD_HEADER;
            new.sides = data[18];new.tracks = data[19];l.sectors = data[20];l.size = data[21] * 64;
        } else {
            if (size % (SECTORS * SECTOR_SIZE) != 0 && size % (9 * SECTOR_SIZE) == 0) l.sectors = 9; // (Pro-Dos, as MS-DOS has them)
            new.tracks = (size + l.sectors * SECTOR_SIZE * 2 - 1) / (l.sectors * SECTOR_SIZE * 2);
        }
        if (new.tracks < 1 || new.tracks > FDC_MOST_TRACKS || new.sides < 1 || new.sides > 2 || l.sectors < 1 || l.sectors > 29 ||
            (l.size != 128 && l.size != 256 && l.size != 512 && l.size != 1024) || (l.size + 62) * l.sectors > TRACK_SIZE - 32) return false;
        new.trackSize = TRACK_SIZE;
        new.isProtected = l.isReadOnly;
        const int each = l.sectors * l.size;
        new.data = _Allocate(new.sides * new.tracks * TRACK_SIZE);
        uint8_t *sectors = _Allocate(each);
        if (new.data == NULL || sectors == NULL || (isEDSK && !_ReadEDSK(&new,data,size))) { free(new.data);free(sectors);return false; }
        if (isSDF) _ReadSDF(&new,data);
        for (int i = 0;i < new.tracks * new.sides && !isEDSK && !isSDF;i++) {
            const int track = i / new.sides,side = i % new.sides,at = _Where(&l,&new,track,side),left = size - at;
            memset(sectors,0,each);
            if (left > 0) memcpy(sectors,data + at,(left > each) ? each : left);
            SECTOR s[29];
            for (int n = 0;n < l.sectors;n++) {
                s[n] = (SECTOR){ { track,side,n + 1,(l.size == 128) ? 0 : (l.size == 256) ? 1 : (l.size == 512) ? 2 : 3 },
                                 sectors + n * l.size,l.size,false,false };
            }
            _MakeTrack(_Track(&new,track,side),s,l.sectors);
        }
        free(sectors);
    }
    _Save(drive);
    if (FDCIsBusy(f)) FDCReset(f);                                                  // (It has a pointer to the old one.)
    free(f->disk[0].data);
    f->disk[0] = new;
    layout[drive] = l;
    snprintf(where[drive],sizeof(where[drive]),"%s",name);
    return true;
}

bool DSKInsert(int drive,const char *name) {
    if (name[0] == '\0') return DSKInsertData(drive,"",NULL,0);
    const int32_t h = STGIsAvailable() ? FSOpenMode((char *)name,FSMODE_READ) : -1;
    if (h < 0) return false;
    const int32_t size = FSSize(h);
    uint8_t *data = (size > 0 && size <= MOST_DATA) ? _Allocate(size) : NULL;
    const bool ok = data != NULL && FSRead(h,data,size) == size;
    FSClose(h);
    const bool isIn = ok && DSKInsertData(drive,name,data,size);
    free(data);
    FSOBJECTINFO info;
    if (isIn && FSStatus((char *)name,&info) == 0 && info.isProtected) sam.fdc[drive].disk[0].isProtected = true;
    return isIn;
}

void DSKUpdate(void) {
    static int quiet = 0;
    quiet = DSKIsBusy() ? 0 : quiet + 1;
    if (quiet == SAVE_FRAMES) DSKSave();
}
void DSKSave(void) { for (int i = 0;i < SAM_DRIVES;i++) _Save(i); }

// *******************************************************************************************
//
//                                       The controllers
//
// *******************************************************************************************

void DSKReset(void) {
    DSKSave();
    for (int i = 0;i < SAM_DRIVES;i++) { sam.fdc[i].is1770 = sam.fdc[i].is1772 = true;FDCReset(&sam.fdc[i]); }
}

static inline int64_t _Time(int64_t now) { return now / (SAM_CLOCK / 1000000); }

uint8_t KEEPINRAM(DSKRead)(int drive,int reg,int64_t now) {
    sam.fdc[drive].side = (reg >> 2) & 1;
    return FDCRead(&sam.fdc[drive],reg & 3,_Time(now));
}

void KEEPINRAM(DSKWrite)(int drive,int reg,uint8_t data,int64_t now) {
    sam.fdc[drive].side = (reg >> 2) & 1;
    FDCWrite(&sam.fdc[drive],reg & 3,data,_Time(now));
}
