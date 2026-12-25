// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      wd1793.c
//      Purpose :   WD1793 : the disk controller, with four drives.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A disk here is every byte of each track, with its gaps, marks and CRCs, as a .dsk file has them. So it finds a
//      sector as a real one does : by looking for its ID as the disk turns. Odd sizes and numbers of sectors just work.
//
//      The disk turns 5 times a second, a byte each 32us. Where it has turned to is worked out from the time, and each
//      stage of a command says when the next is. In a file, the $A1 and $C2 of a mark are ordinary bytes, so a mark is
//      three $A1s and what comes after them.
//
//      The WD1770 has the same commands, but turns the motor on and off itself, and has that in its status. That it has got
//      up to speed stays there after it stops (the Jasmin's ROM looks 2.4 seconds later). It has no ready input, and doesn't
//      compare the side. The WD1772 is one that steps faster.
//
//      The WD2797 (the Dragon's) has an output for the side, which commands set instead of comparing it.
//
//      In single density a byte takes 64us, and gaps are half as long. The marks are kept the same here, which nothing can
//      see but a read of a whole track. A disk of the other density has nothing on it.
//
//      Kinder than a real one : a byte that the CPU isn't ready for is waited for, for up to a few more bytes' time.
//

#include <string.h>
#include "common_module.h"
#include "wd1793_module.h"

#define MOTOR_TURNS     (10)                                                        // A 1770's goes on for this many
#define NEVER           (INT64_MAX / 2)
#define BYTE_US         (f->isSingle ? 64 : 32)
#define MS              (1000)
#define TURNS           (5)                                                         // It looks for a sector for this many
#define SETTLE          (15 * MS)
#define INDEX_US        (4 * MS)
#define START_US        (40)                                                        // From a command being written, to it doing anything
#define LATE_US         (8)                                                         // The CPU isn't ready : look again after this
#define MOST_LATE       (24)                                                        // but only so many times
#define DATA_WITHIN     (60)                                                        // A sector's data comes this soon after its ID
#define WRITE_GAP       (f->isSingle ? 11 : 22)                                                        // Bytes from an ID to where its data is written
#define WRITE_ZEROS     (f->isSingle ? 6 : 12)
#define MARK_CRC        (0xCDB4)                                                    // After three $A1s

enum { BUSY = 1,INDEX = 2,REQUEST = 2,TRACK_0 = 4,LOST = 4,BAD_CRC = 8,NOT_FOUND = 16,LOADED = 32,DELETED = 32,SPUN_UP = 32,PROTECTED = 64,NOT_READY = 128,MOTOR = 128 };
enum { IDLE,START,STEP,VERIFY,GET,PUT,PUT_TRACK,FAIL,DONE,AT_INDEX };

void FDCReset(FDC *f) {
    f->status = f->command = f->track = f->data = 0;f->sector = 1;
    f->interrupt = f->request = false;
    f->drive = f->side = 0;
    f->stage = IDLE;f->direction = 1;f->next = NEVER;f->used = -NEVER;
}

bool FDCIsBusy(const FDC *f) { return f->stage != IDLE; }
int64_t FDCNext(const FDC *f) { return f->next; }

static void _Wait(FDC *f,int stage,int64_t us,int64_t now) { f->stage = stage;f->next = now + us; }

static void _Finish(FDC *f) {
    f->stage = IDLE;f->next = NEVER;
    f->status &= ~BUSY;f->request = false;f->interrupt = true;
}

// *******************************************************************************************
//
//                                          The track
//
// *******************************************************************************************

static FDCDISK *_Disk(FDC *f) { return (f->disk[f->drive].data == NULL) ? NULL : &f->disk[f->drive]; }

/**
 * @return     The track under the head, or NULL.
 */
static uint8_t *_Track(FDC *f) {
    const FDCDISK *d = _Disk(f);
    const int track = f->head[f->drive];
    if (d == NULL || track >= d->tracks || f->side >= d->sides || d->isSingle != f->isSingle) return NULL;
    return d->data + (f->side * d->tracks + track) * d->trackSize;
}

static int _Turn(FDC *f) { const FDCDISK *d = _Disk(f);return (d == NULL) ? 200000 : d->trackSize * (d->isSingle ? 64 : 32); }

static uint16_t _AddCRC(uint16_t crc,uint8_t d) {
    crc ^= d << 8;
    for (int i = 0;i < 8;i++) crc = (crc & 0x8000) ? (crc << 1) ^ 0x1021 : crc << 1;
    return crc;
}

/**
 * @brief      Look for a sector's ID, from where the disk has turned to.
 *
 * @param[in]  isAny  Any at all. Otherwise the one that is wanted
 * @param      far    How many bytes until it has passed
 *
 * @return     Where the ID's 4 bytes are, or -1
 */
static int _FindID(FDC *f,bool isAny,int64_t now,int *far) {
    const uint8_t *b = _Track(f);
    if (b == NULL) return -1;
    const int size = _Disk(f)->trackSize,from = (int)(now % (size * BYTE_US)) / BYTE_US;
    for (int i = 0;i < size;i++) {
        const int p = (from + i) % size;
        if (b[p] != 0xA1 || p + 10 > size || b[p + 1] != 0xA1 || b[p + 2] != 0xA1 || b[p + 3] != 0xFE) continue;
        const uint8_t *id = b + p + 4;
        if (!isAny && (id[0] != f->track || id[2] != f->sector)) continue;
        if (!isAny && !f->is1770 && !f->is2797 && (f->command & 2) && (id[1] & 1) != ((f->command >> 3) & 1)) continue; // (It is to look at the side too.)
        *far = i + 10;
        return p + 4;
    }
    return -1;
}

// *******************************************************************************************
//
//                                         Commands
//
// *******************************************************************************************

/**
 * @brief      Find the sector that is wanted, and wait until its data comes round.
 */
static void _FindSector(FDC *f,int64_t now) {
    int far;
    const int id = _FindID(f,false,now,&far);
    if (id < 0) { _Wait(f,FAIL,TURNS * (int64_t)_Turn(f),now);return; }
    const uint8_t *b = f->bytes = _Track(f);
    const int size = _Disk(f)->trackSize;
    f->left = 128 << (b[id + 3] & 3);
    if ((f->command & 0x20) != 0) {                                                 // Writing : the CPU is asked for the first byte now.
        f->at = id + 6 + WRITE_GAP;
        if (f->at + WRITE_ZEROS + 4 + f->left + 2 > size) { _Wait(f,FAIL,_Turn(f),now);return; }
        f->request = false;f->late = -1;
        _Wait(f,PUT,far * BYTE_US,now);
        return;
    }
    for (int p = id + 6;p < id + 6 + DATA_WITHIN && p + 4 + f->left + 2 <= size;p++) {
        if (b[p] != 0xA1 || b[p + 1] != 0xA1 || b[p + 2] != 0xA1 || (b[p + 3] != 0xFB && b[p + 3] != 0xF8)) continue;
        f->status = (f->status & ~DELETED) | ((b[p + 3] == 0xF8) ? DELETED : 0);
        f->crc = _AddCRC(MARK_CRC,b[p + 3]);
        f->at = p + 4;f->late = 0;
        _Wait(f,GET,(far + p + 5 - (id + 6)) * BYTE_US,now);
        return;
    }
    _Wait(f,FAIL,TURNS * (int64_t)_Turn(f),now);
}

static void _Begin(FDC *f,int64_t now) {
    static const int rates[2][4] = { { 6,12,20,30 },{ 6,12,2,3 } };                 // Milliseconds. The second is the 1772's.
    const int type = f->command >> 4;
    const FDCDISK *d = _Disk(f);
    if (type < 8) {
        f->steps = 0;f->late = rates[f->is1772][f->command & 3] * MS;
        if (type == 0) { f->track = 0xFF;f->data = 0; }                             // Restore : it steps until it is at track 0.
        if (type >= 4) f->direction = (type < 6) ? 1 : -1;
        _Wait(f,STEP,0,now);
        return;
    }
    if (d == NULL && f->is1770) { _Wait(f,FAIL,TURNS * (int64_t)_Turn(f),now);return; }
    if (d == NULL) { f->status |= NOT_READY;_Finish(f);return; }
    const bool isWrite = type == 10 || type == 11 || type == 15;
    if (isWrite && d->isProtected) { f->status |= PROTECTED;_Finish(f);return; }
    if (type < 12) { _FindSector(f,now);return; }
    int far;
    if (type == 12) {                                                               // Read an ID
        const int id = _FindID(f,true,now,&far);
        if (id < 0) { _Wait(f,FAIL,TURNS * (int64_t)_Turn(f),now);return; }
        f->bytes = _Track(f);f->at = id;f->left = 6;f->late = 0;
        _Wait(f,GET,(far - 5) * BYTE_US,now);
        return;
    }
    f->bytes = _Track(f);
    if (f->bytes == NULL) { _Wait(f,FAIL,_Turn(f),now);return; }
    f->at = 0;f->left = d->trackSize;f->late = 0;f->request = isWrite;              // A whole track, from its index
    _Wait(f,isWrite ? PUT_TRACK : GET,_Turn(f) - now % _Turn(f),now);
}

/**
 * @brief      Move the head once, or see that it is there.
 */
static void _Step(FDC *f,int64_t now) {
    const int type = f->command >> 4;
    int *head = &f->head[f->drive];
    const bool isSeek = type < 2;
    const bool isDone = (type == 0) ? *head == 0 : isSeek ? f->track == f->data : f->steps != 0;
    if (!isDone && f->steps < 255) {
        if (isSeek) f->direction = (type == 1 && f->data > f->track) ? 1 : -1;
        if (isSeek || (type & 1)) f->track += f->direction;
        *head += f->direction;
        if (*head < 0) *head = 0;
        if (*head >= FDC_MOST_TRACKS) *head = FDC_MOST_TRACKS - 1;
        f->steps++;
        _Wait(f,STEP,f->late,now);
        return;
    }
    if (type == 0) f->track = 0;
    if (f->command & 4) _Wait(f,VERIFY,SETTLE,now); else _Finish(f);
}

/**
 * @brief      It has moved. Is the track the one that its register says?
 */
static void _Verify(FDC *f,int64_t now) {
    int far;
    const int id = _FindID(f,true,now,&far);
    if (id < 0 || _Track(f)[id] != f->track) { _Wait(f,FAIL,((id < 0) ? 1 : TURNS) * (int64_t)_Turn(f),now);return; }
    _Wait(f,DONE,far * BYTE_US,now);
}

/**
 * @brief      The CPU hasn't taken, or given, the last byte.
 *
 * @return     true to go on waiting for it
 */
static bool _IsLate(FDC *f,int64_t now) {
    if (f->late++ < MOST_LATE) { f->next = now + LATE_US;return true; }
    f->status |= LOST;f->late = 0;
    return false;
}

/**
 * @brief      A sector is done. There may be another.
 */
static void _EndSector(FDC *f,int64_t now) {
    if (!(f->command & 0x10)) { _Finish(f);return; }
    f->sector++;_FindSector(f,now);
}

/**
 * @brief      The next byte for the CPU.
 */
static void KEEPINRAM(_Get)(FDC *f,int64_t now) {
    if (f->request && _IsLate(f,now)) return;
    const int type = f->command >> 4;
    if (f->left == 0) {
        const uint16_t onDisk = (f->bytes[f->at] << 8) | f->bytes[f->at + 1];
        if (type < 12 && f->crc != onDisk) f->status |= BAD_CRC;
        if (type < 12) { if (f->status & BAD_CRC) _Finish(f); else _EndSector(f,now); } else _Finish(f);
        return;
    }
    if (type == 12 && f->left == 6) f->sector = f->bytes[f->at];                    // (The ID's track goes there.)
    f->data = f->bytes[f->at++];f->left--;f->late = 0;
    f->crc = _AddCRC(f->crc,f->data);
    f->request = true;
    f->next = now + ((f->left == 0) ? 3 : 1) * BYTE_US;                             // It reads the CRC before it says that it is done,
}                                                                                   // and the CPU has the time to store the last byte.

static void _Changed(FDC *f) { f->disk[f->drive].isChanged[f->side][f->head[f->drive]] = true; }

/**
 * @brief      The CPU's next byte for a sector. Its mark is written once the first has come.
 */
static void _Put(FDC *f,int64_t now) {
    uint8_t *b = f->bytes;
    if (f->late < 0) { f->late = 0;f->request = true;f->next = now + WRITE_GAP / 2 * BYTE_US;return; } // Ask for the first.
    if (f->request) {
        if (_IsLate(f,now)) return;
        if (f->steps == 0) { _Finish(f);return; }                                   // Not even the first : nothing is written.
        f->data = 0;
    }
    if (f->steps == 0) {
        memset(b + f->at,0,WRITE_ZEROS);f->at += WRITE_ZEROS;
        memset(b + f->at,0xA1,3);b[f->at + 3] = (f->command & 1) ? 0xF8 : 0xFB;
        f->crc = _AddCRC(MARK_CRC,b[f->at + 3]);
        f->at += 4;f->steps = 1;
    }
    b[f->at++] = f->data;f->crc = _AddCRC(f->crc,f->data);
    if (--f->left > 0) { f->request = true;f->late = 0;f->next = now + BYTE_US;return; }
    b[f->at] = f->crc >> 8;b[f->at + 1] = f->crc;b[f->at + 2] = 0xFF;
    _Changed(f);
    f->steps = 0;
    if (f->command & 0x10) _EndSector(f,now + 3 * BYTE_US); else _Wait(f,DONE,3 * BYTE_US,now);
}

/**
 * @brief      The CPU's next byte for a whole track. Some have meanings : $F5 is a mark's $A1, $F6 a $C2, and $F7 writes
 *             the CRC.
 */
static void _PutTrack(FDC *f,int64_t now) {
    if (f->request) { if (_IsLate(f,now)) return;f->data = 0; }
    uint8_t d = f->data;
    if (d == 0xF7 && f->left >= 2) {
        const uint16_t crc = f->crc;
        f->bytes[f->at++] = crc >> 8;f->bytes[f->at++] = crc;f->left -= 2;
        f->next = now + 2 * BYTE_US;
    } else {
        if (d == 0xF5) { d = 0xA1;f->crc = MARK_CRC; } else { if (d == 0xF6) d = 0xC2;f->crc = _AddCRC(f->crc,d); }
        f->bytes[f->at++] = d;f->left--;
        f->next = now + BYTE_US;
    }
    if (f->left == 0) { _Changed(f);_Finish(f);return; }
    f->request = true;f->late = 0;
}

void KEEPINRAM(FDCRun)(FDC *f,int64_t now) {
    while (now >= f->next) {
        const int64_t at = f->next;
        f->next = NEVER;f->used = at;
        switch (f->stage) {
            case START:     f->steps = 0;_Begin(f,at);break;
            case STEP:      _Step(f,at);break;
            case VERIFY:    _Verify(f,at);break;
            case GET:       _Get(f,at);break;
            case PUT:       _Put(f,at);break;
            case PUT_TRACK: _PutTrack(f,at);break;
            case FAIL:      f->status |= NOT_FOUND;_Finish(f);break;
            case AT_INDEX:  f->interrupt = true;_Wait(f,AT_INDEX,_Turn(f),at);break;
            case DONE:      _Finish(f);break;
        }
    }
}

// *******************************************************************************************
//
//                                         Registers
//
// *******************************************************************************************

uint8_t KEEPINRAM(FDCRead)(FDC *f,int reg,int64_t now) {
    FDCRun(f,now);
    if (reg == 1) return f->track;
    if (reg == 2) return f->sector;
    if (reg == 3) { f->request = false;return f->data; }
    f->interrupt = false;
    const FDCDISK *d = _Disk(f);
    uint8_t s = f->status;
    const bool isTurning = f->is1770 && now - f->used < MOTOR_TURNS * (int64_t)_Turn(f);
    if (f->is1770) s |= isTurning ? MOTOR : 0; else if (d == NULL) s |= NOT_READY;
    if (f->command >= 0x80 && (f->command & 0xF0) != 0xD0) return s | (f->request ? REQUEST : 0);
    s &= BUSY | BAD_CRC | NOT_FOUND | NOT_READY;                                    // After a step, or stopping one
    if (f->is1770) s |= (f->used >= 0 && d != NULL) ? SPUN_UP : 0; else if (f->command & 8) s |= LOADED;
    if (f->head[f->drive] == 0) s |= TRACK_0;
    if (d != NULL && now % _Turn(f) < INDEX_US) s |= INDEX;
    if (d != NULL && d->isProtected) s |= PROTECTED;
    return s;
}

void KEEPINRAM(FDCWrite)(FDC *f,int reg,uint8_t d,int64_t now) {
    FDCRun(f,now);
    if (reg == 1) { f->track = d;return; }
    if (reg == 2) { f->sector = d;return; }
    if (reg == 3) { f->data = d;f->request = false;return; }
    if ((d & 0xF0) == 0xD0) {                                                       // Stop
        if (f->stage == IDLE || f->stage == AT_INDEX) { f->command = d;f->status = 0; } // (Then the status is as after a step.)
        f->stage = IDLE;f->next = NEVER;f->status &= ~BUSY;f->request = false;
        f->interrupt = (d & 8) != 0;
        if (d & 4) _Wait(f,AT_INDEX,_Turn(f) - now % _Turn(f),now);
        return;
    }
    if (f->status & BUSY) return;
    f->command = d;f->interrupt = f->request = false;f->status = BUSY;f->used = now;
    if (f->is2797 && d >= 0x80) f->side = (d >> 1) & 1;
    _Wait(f,START,START_US,now);
}
