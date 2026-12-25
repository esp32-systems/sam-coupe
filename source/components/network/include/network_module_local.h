// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      network_module_local.h
//      Purpose :   Network : internals.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include "network_module.h"

#define NET_TIMEOUT         (5000)                                                  // ms to connect, or for a server to say more

//
//      The connection : the Ethernet on the board (ethernet.c). On the PC (the runtime's connection.c)
//      it is always there.
//
bool NETWaitReady(void);                                                            // If it is starting. false : there is none

void NETStartClock(void);

//
//      HTTP, which is ESP-IDF's client on the board (http.c), and libcurl on the PC (the runtime's).
//      Only the network's thread calls these.
//
void *NETHttpOpen(const char *url,int *error);                                      // NULL, and why
int NETHttpRead(void *handle,uint8_t *data,int size);                               // 0 at the end
void NETHttpClose(void *handle);
