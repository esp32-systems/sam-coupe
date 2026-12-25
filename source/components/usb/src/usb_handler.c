// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      usb_handler.c
//      Purpose :   USB Interfaces : TinyUSB's host, on the ESP32-P4's high speed port.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      TinyUSB runs in its own task on core 1 (with FreeRTOS, tuh_task() waits for events).
//      Its callbacks (hid_handler.c) put each report in a queue ; USBUpdate(), called by
//      COMUpdate(), takes them off and dispatches them, so the handlers are called from the
//      application's own task, as on the RP2350.
//
// *******************************************************************************************
// *******************************************************************************************

#include "usb_module.h"
#include "usb_module_local.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "driver/gpio.h"
#include "esp_private/usb_phy.h"

typedef struct {                                                                    // A report waiting to be dispatched.
    uint8_t type,device,instance;
    uint16_t vid,pid;
    uint16_t length;
    uint8_t *allocated;                                                             // Data, if too long for data[] ('D').
    uint8_t data[USB_MAX_REPORT];
} QUEUEDREPORT;

static USBHANDLERFUNCTION usbReportHandlers[USBHANDLERCOUNT];
static bool usbStarted = false;                                                     // Set when USBInitialise() is called.
static uint32_t usbStartTime;                                                       // When USBInitialise() was called.
static volatile uint32_t usbLastChange;                                             // When a device was last mounted or unmounted.
static volatile uint32_t usbChanges;                                                // Number of mounts and unmounts.
static QueueHandle_t reportQueue;
static usb_phy_handle_t phy;

/**
 * @brief      TinyUSB's task : handles USB events for ever.
 *
 * @param      arg   Not used
 */
static void _USBTask(void *arg) {
    const tusb_rhport_init_t init = { .role = TUSB_ROLE_HOST,.speed = TUSB_SPEED_AUTO };
    tusb_init(BOARD_TUH_RHPORT,&init);                                              // Its interrupt goes to this core.
    while (true) {
        tuh_task();
    }
}

/**
 * @brief      Initialise the USB system : reset the hub, set up the PHY and start TinyUSB.
 */
void USBInitialise(void) {
    static bool isInitialised = false;                                              // Only initialise once.
    if (isInitialised) return;
    isInitialised = true;

    COMInitialise();                                                                // Initialise common code.
    for (int i = 0;i < USBHANDLERCOUNT;i++) usbReportHandlers[i] = NULL;            // Remove all report handlers
    reportQueue = xQueueCreate(USB_QUEUE_SIZE,sizeof(QUEUEDREPORT));
    usbStartTime = usbLastChange = COMClock();usbStarted = true;

    gpio_config_t io = { .pin_bit_mask = 1ULL << USB_HUB_RESET_GPIO,.mode = GPIO_MODE_OUTPUT };
    gpio_config(&io);                                                               // Reset the hub.
    gpio_set_level(USB_HUB_RESET_GPIO,0);
    vTaskDelay(pdMS_TO_TICKS(20));
    gpio_set_level(USB_HUB_RESET_GPIO,1);
    vTaskDelay(pdMS_TO_TICKS(200));

    usb_phy_config_t phyConfig = {                                                  // The high speed port's UTMI PHY,
        .controller = USB_PHY_CTRL_OTG,                                             // as a host.
        .target = USB_PHY_TARGET_UTMI,
        .otg_mode = USB_OTG_MODE_HOST,
        .otg_speed = USB_PHY_SPEED_UNDEFINED,
    };
    if (usb_new_phy(&phyConfig,&phy) != ESP_OK) { ERROR("USB PHY");return; }

    xTaskCreatePinnedToCore(_USBTask,"usb",4096,NULL,USB_TASK_PRIORITY,NULL,USB_TASK_CORE);
    COMAddUpdateFunction(USBUpdate);                                                // It has to be updated.
}

/**
 * @brief      Wait until the devices plugged in have been found and set up : at least
 *             USB_SETTLE_MIN ms after USBInitialise(), then USB_SETTLE_QUIET ms with no
 *             mounts or unmounts, but no longer than USB_SETTLE_MAX ms after USBInitialise().
 */
void USBWaitForDevices(void) {
    while (!USBDevicesSettled()) COMUpdate();
}

/**
 * @brief      Check if the devices have been set up, as USBWaitForDevices() waits for.
 *
 * @return     true if they have, or USBInitialise() has not been called (so there is
 *             nothing to wait for).
 */
bool USBDevicesSettled(void) {
    if (!usbStarted) return true;
    uint32_t elapsed = COMClock() - usbStartTime;
    if (elapsed >= USB_SETTLE_MAX) return true;
    return elapsed >= USB_SETTLE_MIN && COMClock() - usbLastChange >= USB_SETTLE_QUIET;
}

/**
 * @brief      Count of devices mounted and unmounted since USBInitialise(). If this
 *             changes, a device has been plugged in or taken out.
 *
 * @return     The count
 */
uint32_t USBDeviceChanges(void) {
    return usbChanges;
}

/**
 * @brief      Install a USB Report Handler
 *
 * @param[in]  handler  The handler function
 *
 * @return     true if successfully installed.
 */
bool USBInstallHandler(USBHANDLERFUNCTION handler) {
    for (int i = 0;i < USBHANDLERCOUNT;i++) {                                       // Find a blank entry
        if (usbReportHandlers[i] == NULL) {
            usbReportHandlers[i] = handler;                                         // Mark this as getting a report.
            return true;
        }
    }
    return false;
}

/**
 * @brief      Queue a report, from TinyUSB's task, to be dispatched by USBUpdate().
 *
 * @param[in]  type      Report type 'K' 'M' 'G' 'D' 'U'
 * @param[in]  device    USB device address
 * @param[in]  instance  HID interface instance
 * @param[in]  vid       Vendor ID
 * @param[in]  pid       Product ID
 * @param      data      Report data (copied)
 * @param[in]  length    Length in bytes
 */
void USBQueueReport(uint8_t type,uint8_t device,uint8_t instance,uint16_t vid,uint16_t pid,const uint8_t *data,uint16_t length) {
    QUEUEDREPORT q = { .type = type,.device = device,.instance = instance,.vid = vid,.pid = pid,.length = length };
    if (length > USB_MAX_REPORT) {                                                  // Long : a copy, freed when dispatched.
        q.allocated = malloc(length);
        if (q.allocated == NULL) return;
        memcpy(q.allocated,data,length);
    } else if (length > 0) {
        memcpy(q.data,data,length);
    }
    if (xQueueSend(reportQueue,&q,0) != pdTRUE) {                                   // Full : lose it.
        free(q.allocated);
    }
    USBHIDAppTask();                                                                // Also links in hid_handler.c, whose
}                                                                                   // TinyUSB callbacks are otherwise
                                                                                    // never pulled from the library.

/**
 * @brief      Dispatch a report to handler or handlers.
 *
 * @param[in]  type      Report type 'K' 'M' 'G' 'D' 'U'
 * @param[in]  device    USB device address
 * @param[in]  instance  HID interface instance
 * @param[in]  vid       Vendor ID
 * @param[in]  pid       Product ID
 * @param      report    Data in report
 * @param[in]  len       Length of the report in bytes.
 */
void USBDispatchReport(uint8_t type,uint8_t device,uint8_t instance,uint16_t vid, uint16_t pid, uint8_t *report, uint16_t len) {
    bool consumed = false;
    USBREPORT r;                                                                    // Create a report record
    r.type = type;r.device = device;r.instance = instance;
    r.vid = vid;r.pid = pid;r.data = report;r.length = len;
    for (int i = 0;i < USBHANDLERCOUNT;i++) {
        if (!consumed && usbReportHandlers[i] != NULL) {                            // If not consumed, and handler found.
            consumed = (*usbReportHandlers[i])(&r);                                 // Call the handler, and do no more if the handler consumes it.
        }
    }
}

/**
 * @brief      Give the handlers a report as if a device had sent it, for tests.
 */
void USBPretend(USBREPORT *r) {
    USBDispatchReport(r->type,r->device,r->instance,r->vid,r->pid,r->data,r->length);
}

/**
 * @brief      Dispatch the reports TinyUSB's task has queued.
 */
void USBUpdate(void) {
    QUEUEDREPORT q;
    while (xQueueReceive(reportQueue,&q,0) == pdTRUE) {
        USBDispatchReport(q.type,q.device,q.instance,q.vid,q.pid,(q.allocated != NULL) ? q.allocated : q.data,q.length);
        free(q.allocated);
    }
    USBHIDAppTask();                                                                // Also links in hid_handler.c, whose
}                                                                                   // TinyUSB callbacks are otherwise
                                                                                    // never pulled from the library.

/**
 * @brief      Mount callback
 *
 * @param[in]  dev_addr  The device address
 */
void tuh_mount_cb(uint8_t dev_addr) {
    LOG("A device with address %d is mounted", dev_addr);
    usbChanges++;usbLastChange = COMClock();
}

/**
 * @brief      Unmount callback
 *
 * @param[in]  dev_addr  The device address
 */
void tuh_umount_cb(uint8_t dev_addr) {
    LOG("A device with address %d is unmounted", dev_addr);
    usbChanges++;usbLastChange = COMClock();
}
