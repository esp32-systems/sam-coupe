// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      network_module.h
//      Purpose :   Files on the network : http:// https:// and tcp://
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The network can be slow, so nothing here waits. A request is made, and done by a thread of
//      its own (on core 1 of the board), one after another. NETIsDone() says when.
//

#pragma once

#include <stdint.h>
#include <stdbool.h>

#include "common_module.h"

#define NETERR_NOTFOUND     (-1)                                                    // The ESP32's own numbers for these
#define NETERR_TOOMANY      (-2)
#define NETERR_PARAMETER    (-3)
#define NETERR_EOF          (-4)
#define NETERR_OTHER        (-6)

typedef enum { NET_OPEN,NET_READ,NET_WRITE,NET_CLOSE } NETACTION;

typedef struct _NETREQUEST {
    NETACTION action;
    int connection;                                                                 // From NET_OPEN's result
    uint8_t *data;                                                                  // To write, or what was read
    int size;                                                                       // How much, or the most to read
    int result;                                                                     // Once done : a number, or an error
    bool done,forgotten;                                                            // (The network's.)
    struct _NETREQUEST *next;
} NETREQUEST;

typedef enum { NET_OFF,NET_BROKEN,NET_NOCABLE,NET_NOADDRESS,NET_READY } NETSTATE;

void NETInitialise(void);                                                           // Start it. It doesn't wait.
NETSTATE NETGetState(void);
void NETSetOn(bool on);                                                             // Turn it on or off. It takes a moment.
bool NETIsOn(void);
void NETPretendCable(bool in);                                                      // For testing : as if it were pulled out

#define NET_ZONES           (15)                                                    // Time zones (the board's : clock.c)
#define NET_ZONE_START      (1)
void NETSetZone(int n);
int NETGetZone(void);
const char *NETGetZoneName(void);
const char *NETGetAddress(void);                                                    // Its own, as text, "" if it has none

NETREQUEST *NETAsk(NETACTION action,int connection,const void *data,int size);      // NULL if there is no memory
bool NETIsDone(NETREQUEST *r);
void NETWait(NETREQUEST *r);
void NETForget(NETREQUEST *r);                                                      // Always, when finished with, done or not
