// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      storage.c
//      Purpose :   Storage : starts the file layer, and mounts the card (or USB key).
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "storage_module.h"
#include "storage_module_local.h"

static bool available = false;                                                      // Card (key) mounted.

/**
 * @brief      Start the storage : the file layer, and mount the card or key. Can be called
 *             more than once.
 */
void STGInitialise(void) {
    static bool isInitialised = false;
    if (isInitialised) return;
    isInitialised = true;
    COMInitialise();
    STGStartLED();
    FSInitialise();                                                                 // The file and directory records,
    FSCDInitialise();                                                               // and the current directory.
    available = STGMount();
    LOG("Storage (%s) %s",USESDCARD ? "SD card" : "USB key",available ? "mounted" : "not available");
}

/**
 * @brief      Check that there is storage to use.
 *
 * @return     true if the card (or key) is mounted.
 */
bool STGIsAvailable(void) {
    return available;
}
