// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      hid_handler.c      
//      Purpose :   Handles HID devices : TinyUSB's callbacks, in its task, queue the reports
//                  (usb_handler.c) for USBUpdate() to dispatch.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "usb_module.h"
#include "usb_module_local.h"

static void _ProcessKeyboardReport(hid_keyboard_report_t const *report);
static void _ProcessMouseReport(hid_mouse_report_t const * report);

/**
 * @brief      Called every USB tick, but doesn't actually do anything at the moment.
 */
void USBHIDAppTask(void) {
}

// *******************************************************************************************
// 
//                                  CALLBACKS & DISPATCHERS
// 
// *******************************************************************************************

/**
 * @brief      Invoked when HID device mounted.
 *
 * @param[in]  dev_addr     The dev address
 * @param[in]  instance     The instance
 * @param      desc_report  The description report
 * @param[in]  desc_len     The description length
 */
void tuh_hid_mount_cb(uint8_t dev_addr, uint8_t instance, uint8_t const* desc_report, uint16_t desc_len)
{
    LOG("HID device address = %d, instance = %d is mounted", dev_addr, instance);
    uint8_t const itf_protocol = tuh_hid_interface_protocol(dev_addr, instance);
    if (itf_protocol == HID_ITF_PROTOCOL_NONE) {                                    // Not the keyboard or mouse : pass the report
        uint16_t vid, pid;                                                          // descriptor on, for the gamepad code to decode.
        tuh_vid_pid_get(dev_addr, &vid, &pid);
        USBQueueReport('D',dev_addr,instance,vid,pid,desc_report,desc_len);
    }
    if ( !tuh_hid_receive_report(dev_addr, instance) ) {                            // tuh_hid_report_received_cb() gets reports.
        LOG("Error: cannot request to receive report");
    }
}

/**
 * @brief      Invoked when device with hid interface is un-mounted
 *
 * @param[in]  dev_addr  The dev address
 * @param[in]  instance  The instance
 */
void tuh_hid_umount_cb(uint8_t dev_addr, uint8_t instance)
{
    LOG("HID device address = %d, instance = %d is unmounted", dev_addr, instance);
    USBQueueReport('U',dev_addr,instance,0,0,NULL,0);
}


/**
 * @brief      Invoked when received report from device via interrupt endpoint
 *
 * @param[in]  dev_addr  The dev address
 * @param[in]  instance  The instance
 * @param      report    The report
 * @param[in]  len       The length
 */
void tuh_hid_report_received_cb(uint8_t dev_addr, uint8_t instance, uint8_t const* report, uint16_t len)
{
    uint16_t vid, pid;
    tuh_vid_pid_get(dev_addr, &vid, &pid);

    uint8_t const itf_protocol = tuh_hid_interface_protocol(dev_addr, instance);

    switch (itf_protocol) {
        case HID_ITF_PROTOCOL_KEYBOARD:
            _ProcessKeyboardReport( (hid_keyboard_report_t const*) report );
            break;

        case HID_ITF_PROTOCOL_MOUSE:
            _ProcessMouseReport( (hid_mouse_report_t const*) report );
            break;

        default:                                                                    // Anything else, as it is (with its report
            USBQueueReport('G',dev_addr,instance,vid,pid,report,len);               // ID if it has them).
            break;
    }

    // continue to request to receive report
    if ( !tuh_hid_receive_report(dev_addr, instance)) {
        LOG("Error: cannot request to receive report");
    }
}

// *******************************************************************************************
// 
//                                          KEYBOARD
// 
// *******************************************************************************************

/**
 * @brief      Process a keyboard report, if you can call it that. 
 *
 * @param      report   report to process
 */

static void _ProcessKeyboardReport(hid_keyboard_report_t const *report)
{
    static uint8_t keyboardReport[8];                                               // Unpack into a simple 8 byte buffer.
    keyboardReport[0] = report->modifier;                                           // Okay, this could change but it isn't going to anytime soon.
    keyboardReport[1] = report->reserved;
    for (int i = 0;i < 6;i++) {
        keyboardReport[i+2] = report->keycode[i];
    }
    USBQueueReport('K',0,0,0,0,keyboardReport,sizeof(keyboardReport));              // Tell the handler about it.
}

// *******************************************************************************************
// 
//                                          MOUSE
// 
// *******************************************************************************************

/**
 * @brief      Process the mouse report
 *
 * @param      report  report
 */
static void _ProcessMouseReport(hid_mouse_report_t const * report)
{
    uint8_t mouseReport[9];
    mouseReport[0] = report->x & 0xFF;
    mouseReport[1] = report->x >> 8;
    mouseReport[2] = report->y & 0xFF;
    mouseReport[3] = report->y >> 8;
    mouseReport[4] = report->wheel & 0xFF;
    mouseReport[5] = report->wheel >> 8;
    mouseReport[6] = (report->buttons & MOUSE_BUTTON_LEFT) ? 0xFF:0x00;
    mouseReport[7] = (report->buttons & MOUSE_BUTTON_MIDDLE) ? 0xFF:0x00;
    mouseReport[8] = (report->buttons & MOUSE_BUTTON_RIGHT) ? 0xFF:0x00;
    USBQueueReport('M',0,0,0,0,mouseReport,sizeof(mouseReport));
}
