// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      connection.c
//      Purpose :   The network, on the PC : the PC's own.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "network_module_local.h"

//
//      The time zone is the PC's own. The number is kept, as the settings might be the board's.
//
static bool isOn = true;
static int zone = NET_ZONE_START;

void NETInitialise(void) {}
void NETSetOn(bool on) { isOn = on; }
bool NETIsOn(void) { return isOn; }
NETSTATE NETGetState(void) { return isOn ? NET_READY : NET_OFF; }
const char *NETGetAddress(void) { return isOn ? "This PC's" : ""; }
void NETPretendCable(bool in) {}
void NETSetZone(int n) { zone = n; }
int NETGetZone(void) { return zone; }
const char *NETGetZoneName(void) { return "This PC's"; }
bool NETWaitReady(void) { return isOn; }
