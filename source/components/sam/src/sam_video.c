// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      sam_video.c
//      Purpose :   Turning lines into the picture, on core 1
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The machine queues what each line has, and what changes in it. A task on core 1 makes its colours, and the display's. The
//      PC does it at once. A line the same as it was in the last frame isn't drawn.
//
//      It is 320 x 240, shown 3 x 3, so 960 x 720 of the display's 1280 x 720. Mode 3 has two pixels in each, so two are three of
//      the display's, the middle one between them. (From coco-dragon's coco_video.c.)
//

#include <string.h>
#include <stdlib.h>
#include <stddef.h>
#include "common_module.h"
#include "display_module.h"
#include "sam_module.h"
#ifndef RUNTIME
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#endif

#define SCALE           (3)
#define WIDTH           (SAM_WIDTH * SCALE)
#define LEFT            ((DSP_WIDTH - WIDTH) / 2 * DSP_BYTES_PER_PIXEL)
#define TOP             ((DSP_HEIGHT - SAM_SHOWN * SCALE) / 2)
#define BLACK           (0x80)                                                      // When there is no picture

static volatile bool redraw = true;                                                 // The next frame, all of it
static struct { uint32_t a,b; } seen[SAM_SHOWN];                                   // What is on the display : checksums

#define TURN(x,n)       (((x) << (n)) | ((x) >> (32 - (n))))                        // A multiply only changes the bits above it
static uint32_t colours[256];

static void *_Allocate(int size) {
    #ifdef RUNTIME
    return calloc(1,size);
    #else
    return heap_caps_calloc(1,size,MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
    #endif
}

/**
 * @brief      The 128 colours : each of red, green and blue has two bits, and bit 3 makes them all half a step brighter.
 */
static void _MakeColours(void) {
    for (int i = 0;i < SAM_COLOURS;i++) {
        const int bright = (i >> 3) & 1;
        const int r = ((i >> 5) & 1) * 4 + ((i >> 1) & 1) * 2 + bright,g = ((i >> 6) & 1) * 4 + ((i >> 2) & 1) * 2 + bright,b = ((i >> 4) & 1) * 4 + (i & 1) * 2 + bright;
        colours[i] = ((r * 255 / 7) << 16) | ((g * 255 / 7) << 8) | (b * 255 / 7);
    }
}

/**
 * @brief      A line's colours, 0-127, for its 320 pixels, or 640 in mode 3.
 */
static void KEEPINRAM(_Decode)(const SAMLINE *l,uint8_t *to,bool isFine) {
    uint8_t clut[16],border = l->border;
    const SAMCHANGE *next = l->change,*end = l->change + l->changes;
    const int each = isFine ? 16 : 8;
    memcpy(clut,l->clut,16);
    for (int cell = 0;cell < SAM_CELLS;cell++) {
        while (next < end && next->cell <= cell) {
            if (next->what == CHANGE_BORDER) border = next->value; else clut[next->what] = next->value;
            next++;
        }
        const int x = cell - SAM_LEFT_CELLS;
        if (!l->isPicture || x < 0 || x >= 32) {
            memset(to,(border == 0xFF) ? BLACK : clut[border],each);
            to += each;
            continue;
        }
        if (l->mode >= 2) {
            const uint8_t *p = l->data + x * 4;
            const uint8_t *four = clut + l->high;
            if (isFine) for (int i = 0;i < 4;i++,p++) { *to++ = four[*p >> 6];*to++ = four[(*p >> 4) & 3];*to++ = four[(*p >> 2) & 3];*to++ = four[*p & 3]; }
            else for (int i = 0;i < 4;i++,p++) { *to++ = clut[*p >> 4];*to++ = clut[*p & 15]; }
        } else {
            const uint8_t bits = l->data[x],a = l->data[32 + x];
            const uint8_t ink = clut[((a >> 3) & 8) | (a & 7)],paper = clut[(a >> 3) & 15];
            for (int b = 0x80;b != 0;b >>= 1) *to++ = (bits & b) ? ink : paper;
        }
    }
}

static void KEEPINRAM(_Fine)(uint32_t *to,const uint8_t *p) {
    for (int x = 0;x < SAM_WIDTH * 2;x += 8,p += 8,to += 9) {
        uint32_t c[12];
        for (int i = 0;i < 4;i++) {
            const uint32_t a = colours[p[i * 2]],b = colours[p[i * 2 + 1]];
            c[i * 3] = a;c[i * 3 + 1] = ((a & 0xFEFEFE) + (b & 0xFEFEFE)) >> 1;c[i * 3 + 2] = b;
        }
        for (int i = 0;i < 3;i++) {
            const uint32_t *d = c + i * 4;
            to[i * 3] = d[0] | (d[1] << 24);to[i * 3 + 1] = (d[1] >> 8) | (d[2] << 16);to[i * 3 + 2] = (d[2] >> 16) | (d[3] << 8);
        }
    }
}

static void KEEPINRAM(_Coarse)(uint32_t *to,const uint8_t *p) {                     // 4 pixels are 9 words
    for (int x = 0;x < SAM_WIDTH;x += 4,p += 4,to += 9) {
        const uint32_t a = colours[p[0]],b = colours[p[1]],c = colours[p[2]],d = colours[p[3]];
        to[0] = a | (a << 24);to[1] = (a >> 8) | (a << 16);to[2] = (a >> 16) | (b << 8);
        to[3] = b | (b << 24);to[4] = (b >> 8) | (c << 16);to[5] = (c >> 16) | (c << 8);
        to[6] = c | (d << 24);to[7] = (d >> 8) | (d << 16);to[8] = (d >> 16) | (d << 8);
    }
}

typedef struct { uint32_t a,b; } SUM;

/**
 * @brief      Add to a checksum. It is of words, and then what bytes are left.
 */
static inline void _Add(SUM *s,const void *from,int size) {
    const uint32_t *p = from;
    for (;size >= 4;size -= 4,p++) { s->a = TURN(s->a ^ *p,13) * 0x9E3779B1u;s->b = TURN(s->b ^ *p,17) * 0x85EBCA6Bu; }
    for (const uint8_t *q = (const uint8_t *)p;size > 0;size--,q++) { s->a = TURN(s->a ^ *q,13) * 0x9E3779B1u;s->b = TURN(s->b ^ *q,17) * 0x85EBCA6Bu; }
}

/**
 * @brief      Is it to be drawn ? Not if it is what is there already. It is known by a checksum, in memory on the chip : on the
 *             board, copying the line to the queue takes longer than making that.
 */
static bool KEEPINRAM(_IsWanted)(const SAMLINE *l) {
    static bool all = false;
    if (l->line == 0) { all = redraw;redraw = false; }
    SUM s = { 0,1 };
    _Add(&s,l,l->isPicture ? offsetof(SAMLINE,change) : offsetof(SAMLINE,data));
    _Add(&s,l->change,l->changes * sizeof(SAMCHANGE));
    if (!all && seen[l->line].a == s.a && seen[l->line].b == s.b) return false;
    seen[l->line].a = s.a;seen[l->line].b = s.b;
    return true;
}

/**
 * @brief      Draw a line.
 */
static void KEEPINRAM(_Do)(const SAMLINE *l) {
    static uint8_t decoded[SAM_WIDTH * 2];
    const bool isFine = l->isPicture && l->mode == 2;
    _Decode(l,decoded,isFine);
    uint8_t *buffer = DSPRowBuffer();
    if (isFine) _Fine((uint32_t *)(buffer + LEFT),decoded); else _Coarse((uint32_t *)(buffer + LEFT),decoded);
    DSPRowOutput(buffer,LEFT,WIDTH * DSP_BYTES_PER_PIXEL,TOP + l->line * SCALE,SCALE);
}

// *******************************************************************************************
//
//                                          The queue
//
// *******************************************************************************************

#ifdef RUNTIME

static bool _QueueInitialise(void) { return true; }
void VIDLine(const SAMLINE *l) { if (_IsWanted(l)) _Do(l); }
bool VIDReady(void) { return true; }
void VIDFlush(void) { }
void VIDFrame(void) { }

#else

#define JOBS            (256)                                                       // More than a frame, and a power of 2
#define MOST_LEFT       (64)                                                        // Of the last frame, for another to be drawn
#define WAKE_AT         (8)                                                         // Waking the task costs more than queueing.
#define VIDEO_CORE      (1)
#define VIDEO_PRIORITY  (3)                                                         // Below the sound's and USB's

static SAMLINE *jobs;
static uint32_t added = 0,taken = 0;                                                // Ever
static bool sleeping = false;
static TaskHandle_t task = NULL;

#define GET(v)      __atomic_load_n(&(v),__ATOMIC_SEQ_CST)
#define SET(v,n)    __atomic_store_n(&(v),n,__ATOMIC_SEQ_CST)

static void KEEPINRAM(_Task)(void *arg) {
    while (true) {
        while (taken != GET(added)) { _Do(&jobs[taken % JOBS]);SET(taken,taken + 1); }
        SET(sleeping,true);                                                         // None : sleep, unless one came just now
        if (taken == GET(added)) ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
        SET(sleeping,false);
    }
}

static void KEEPINRAM(_Wake)(void) { if (GET(sleeping)) xTaskNotifyGive(task); }

void KEEPINRAM(VIDLine)(const SAMLINE *l) {
    if (!_IsWanted(l)) return;
    if (added - GET(taken) >= JOBS) { _Wake();while (added - GET(taken) >= JOBS) { } }
    SAMLINE *to = &jobs[added % JOBS];                                              // Only what is used is copied.
    memcpy(to,l,l->isPicture ? sizeof(SAMLINE) - sizeof(to->change) : offsetof(SAMLINE,data));
    memcpy(to->change,l->change,l->changes * sizeof(SAMCHANGE));
    SET(added,added + 1);
    if (added - GET(taken) >= WAKE_AT) _Wake();
}

bool KEEPINRAM(VIDReady)(void) { return added - GET(taken) < MOST_LEFT; }

void KEEPINRAM(VIDFrame)(void) { if (GET(taken) != added) _Wake(); }

/**
 * @brief      Wait until everything queued is drawn, as the frame buffer is wanted.
 */
void VIDFlush(void) {
    if (xTaskGetCurrentTaskHandle() == task) return;                                // (It is the drawing that wants it.)
    _Wake();
    while (GET(taken) != added) vTaskDelay(1);
}

static bool _QueueInitialise(void) {
    jobs = _Allocate(JOBS * sizeof(SAMLINE));
    if (jobs == NULL) return false;
    xTaskCreatePinnedToCore(_Task,"video",4096,NULL,VIDEO_PRIORITY,&task,VIDEO_CORE);
    DSPSetWait(VIDFlush);
    return true;
}

#endif

bool VIDInitialise(void) {
    _MakeColours();
    return _QueueInitialise();
}


void VIDRedraw(void) { redraw = true; }
