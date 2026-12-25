// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      wd1793test.c
//      Purpose :   Tests the disk controller, as a WD1770, in both densities.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdio.h>
#include <string.h>
#include "wd1793_module.h"

#define TRACKS          (3)
#define SINGLE          (3125)
#define DOUBLE          (6250)

static int failed = 0;
static void _Check(const char *what,bool ok) { printf("%-72s %s\n",what,ok ? "ok" : "WRONG");if (!ok) failed++; }

static uint8_t data[TRACKS * DOUBLE];
static FDC f;
static int64_t now = 0;

static uint8_t *_Fill(uint8_t *p,uint8_t d,int n) { memset(p,d,n);return p + n; }

static uint8_t *_End(const uint8_t *from,uint8_t *p) {
    uint16_t crc = 0xFFFF;
    for (;from < p;from++) { crc ^= *from << 8;for (int i = 0;i < 8;i++) crc = (crc & 0x8000) ? (crc << 1) ^ 0x1021 : crc << 1; }
    *p++ = crc >> 8;*p++ = crc;
    return p;
}

static void _Format(bool isSingle) {
    const int size = isSingle ? SINGLE : DOUBLE;
    memset(&f,0,sizeof(f));memset(data,isSingle ? 0xFF : 0x4E,sizeof(data));
    for (int t = 0;t < TRACKS;t++) {
        uint8_t *p = data + t * size + 16,*from;
        for (int s = 0;s < 5;s++) {
            p = _Fill(p,0,6);from = p;p = _Fill(p,0xA1,3);*p++ = 0xFE;*p++ = t;*p++ = 0;*p++ = s;*p++ = 1;p = _End(from,p);
            p += isSingle ? 11 : 22;
            p = _Fill(p,0,isSingle ? 6 : 12);from = p;p = _Fill(p,0xA1,3);*p++ = 0xFB;
            for (int i = 0;i < 256;i++) *p++ = i ^ (t * 16 + s);
            p = _End(from,p);p += 10;
        }
    }
    f.disk[0] = (FDCDISK){ .data = data,.tracks = TRACKS,.sides = 1,.trackSize = size,.isSingle = isSingle };
    f.is1770 = true;FDCReset(&f);f.isSingle = isSingle;
}

/**
 * @brief      Do a command, moving its bytes as soon as they are asked for.
 *
 * @return     How many bytes were moved
 */
static int _Do(uint8_t command,uint8_t *bytes,bool isWrite,int64_t *us) {
    int n = 0;
    const int64_t from = now;
    FDCWrite(&f,0,command,now);
    while (!f.interrupt && now - from < 5000000) {
        now += 8;FDCRun(&f,now);
        if (f.request && isWrite) FDCWrite(&f,3,bytes[n++],now); else if (f.request) bytes[n++] = FDCRead(&f,3,now);
    }
    if (us != NULL) *us = now - from;
    return n;
}

static void _Seek(int track) { FDCWrite(&f,3,track,now);_Do(0x10,NULL,false,NULL); }

static void _Both(bool isSingle) {
    uint8_t b[8192];
    int64_t us;
    printf("%s density\n",isSingle ? "Single" : "Double");
    _Format(isSingle);
    _Do(0x00,b,false,NULL);
    _Check("Restore goes to track 0",f.track == 0 && (FDCRead(&f,0,now) & 4));
    _Seek(2);
    _Check("Seek goes to track 2",f.track == 2 && f.head[0] == 2 && !(FDCRead(&f,0,now) & 4));
    FDCWrite(&f,2,3,now);
    int n = _Do(0x80,b,false,&us);
    bool ok = n == 256;
    for (int i = 0;i < 256;i++) ok = ok && b[i] == (uint8_t)(i ^ (2 * 16 + 3));
    _Check("A sector is read, all of it",ok && (FDCRead(&f,0,now) & 0x1C) == 0);
    for (int i = 0;i < 256;i++) b[i] = 255 - i;
    FDCWrite(&f,2,1,now);n = _Do(0xA0,b,true,NULL);
    _Check("A sector is written",n == 256 && (FDCRead(&f,0,now) & 0x5C) == 0 && f.disk[0].isChanged[0][2]);
    memset(b,0,sizeof(b));FDCWrite(&f,2,1,now);_Do(0x80,b,false,NULL);
    ok = true;for (int i = 0;i < 256;i++) ok = ok && b[i] == 255 - i;
    _Check("and read back, with its CRC right",ok && (FDCRead(&f,0,now) & 0x1C) == 0);
    FDCWrite(&f,2,2,now);_Do(0x80,b,false,NULL);
    ok = true;for (int i = 0;i < 256;i++) ok = ok && b[i] == (uint8_t)(i ^ 0x22);
    _Check("The sector after it is still whole",ok && (FDCRead(&f,0,now) & 0x1C) == 0);
    FDCWrite(&f,2,9,now);n = _Do(0x80,b,false,&us);
    _Check("One that isn't there isn't found, after five turns",n == 0 && (FDCRead(&f,0,now) & 0x10) && us > 900000 && us < 1300000);
    f.disk[0].isProtected = true;FDCWrite(&f,2,1,now);n = _Do(0xA0,b,true,NULL);
    _Check("A protected disk isn't written to",n == 0 && (FDCRead(&f,0,now) & 0x40));
    f.isSingle = !isSingle;FDCWrite(&f,2,1,now);n = _Do(0x80,b,false,NULL);
    _Check("In the other density nothing is found",n == 0 && (FDCRead(&f,0,now) & 0x10));
}

int main(void) {
    _Both(true);_Both(false);
    printf("%d wrong\n",failed);
    return failed != 0;
}
