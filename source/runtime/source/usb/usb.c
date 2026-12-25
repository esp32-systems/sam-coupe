// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      usb.c
//      Purpose :   USB functions
//      Date :      4th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <runtime.h>

static int handlerCount = 0;
static USBHANDLERFUNCTION handlers[8];

/**
 * @brief      Initialise the USB system.
 */
void USBInitialise(void) {    
    handlerCount = 0;
}


/**
 * @brief      Wait for the USB devices : nothing to wait for in the emulator.
 */
void USBWaitForDevices(void) {
}

/**
 * @brief      The devices are always set up in the emulator.
 *
 * @return     true
 */
bool USBDevicesSettled(void) {
    return true;
}

/**
 * @brief      Count of devices mounted and unmounted : they never change in the emulator.
 *
 * @return     0
 */
uint32_t USBDeviceChanges(void) {
    return 0;
}

/**
 * @brief      Add a new packet handler
 *
 * @param[in]  handler  packet handler
 *
 * @return     true if successful.
 */
bool USBInstallHandler(USBHANDLERFUNCTION handler) {
    if (handlerCount == 8) return false;
    handlers[handlerCount++] = handler;
    return true;
}

/**
 * @brief      Dispatch packet to handlers
 *
 * @param      r     Packet to dispatch.
 */
void USBDispatchPacket(USBREPORT *r) {
    // printf("%c %04x:%04x ",r->type,r->vid,r->pid);
    // for (int i = 0;i < r->length;i++) printf("%02x ",r->data[i]);
    // printf("(%d)\n",r->length);

    bool consumed = false;
    for (int i = 0;i < handlerCount;i++) {
        if (!consumed) {
            consumed = (*handlers[i])(r);
        }
    }
}

void USBPretend(USBREPORT *r) { USBDispatchPacket(r); }                             // For tests
