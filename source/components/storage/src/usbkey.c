// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      usbkey.c
//      Purpose :   A USB key (USESDCARD 0) : TinyUSB's mass storage host, as FatFs drive 0.
//      Date :      11th December 2026
//      Author :    Veselin Sladkov, Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Only one USB key is supported. TinyUSB runs in its own task, so a read or write here
//      (in the application's task) starts the transfer and waits for its callback. The key
//      is mounted from STGMount(), not from TinyUSB's callback, as mounting reads the key,
//      which needs TinyUSB's task to be free.
//
// *******************************************************************************************
// *******************************************************************************************

#include "storage_module.h"
#include "storage_module_local.h"

#if !USESDCARD

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "diskio_impl.h"
#include "usb_module.h"
#include "tusb.h"

static FATFS keyVolume;                                                             // File system on the USB key.
static volatile uint8_t keyAddress = 0;                                             // USB device address of the key, 0 if none.
static volatile bool keyReady = false;                                              // Inquiry done : it can be mounted.
static volatile bool ioBusy = false;                                                // Set while a read/write is in progress.
static volatile bool ioOK = false;                                                  // Result of the last read/write.
static scsi_inquiry_resp_t inquiry;

/**
 * @brief      The key has answered its inquiry (TinyUSB's task) : it can be mounted.
 *
 * @param[in]  dev_addr  The device address
 * @param      cb_data   The command's result
 *
 * @return     true
 */
static bool InquiryComplete(uint8_t dev_addr,tuh_msc_complete_data_t const *cb_data) {
    if (cb_data->csw->status != 0) {
        LOG("MSC SCSI inquiry failed");
        return false;
    }
    if (keyAddress != 0) {                                                          // Already have a key.
        LOG("Only one USB key is supported");
        return false;
    }
    uint32_t blocks = tuh_msc_get_block_count(dev_addr,cb_data->cbw->lun);
    uint32_t size = tuh_msc_get_block_size(dev_addr,cb_data->cbw->lun);
    LOG("USB key : %.8s %.16s rev %.4s, %u MB",inquiry.vendor_id,inquiry.product_id,inquiry.product_rev,
            (unsigned)((uint64_t)blocks * size / (1024 * 1024)));
    keyAddress = dev_addr;
    keyReady = true;
    return true;
}

/**
 * @brief      A mass storage device has been plugged in : ask what it is.
 *
 * @param[in]  dev_addr  The device address
 */
void tuh_msc_mount_cb(uint8_t dev_addr) {
    tuh_msc_inquiry(dev_addr,0,&inquiry,InquiryComplete,0);
}

/**
 * @brief      A mass storage device has been taken out.
 *
 * @param[in]  dev_addr  The device address
 */
void tuh_msc_umount_cb(uint8_t dev_addr) {
    if (dev_addr != keyAddress) return;                                             // Not the key in use.
    keyReady = false;
    keyAddress = 0;
    ioBusy = false;                                                                 // Anything in progress will never finish.
}

/**
 * @brief      A read or write has finished (TinyUSB's task).
 *
 * @return     true
 */
static bool IOComplete(uint8_t dev_addr,tuh_msc_complete_data_t const *cb_data) {
    ioOK = (cb_data->csw->status == 0);                                             // Did the SCSI command succeed ?
    ioBusy = false;
    return true;
}

/**
 * @brief      Wait for the read or write started to finish.
 *
 * @return     true if it worked.
 */
static bool WaitForIO(void) {
    uint32_t timeOut = COMClock() + USBKEY_IO_TIMEOUT;
    while (ioBusy && COMClock() < timeOut) {                                        // Until done, taken out (which clears
        vTaskDelay(1);                                                              // busy) or timed out.
    }
    if (ioBusy) {
        LOG("USB key read/write timed out");
        ioBusy = false;
        return false;
    }
    return ioOK;
}

static DSTATUS KeyStatus(BYTE pdrv) {
    return (keyAddress != 0 && tuh_msc_mounted(keyAddress)) ? 0 : STA_NODISK;
}

static DSTATUS KeyInitialise(BYTE pdrv) {
    return KeyStatus(pdrv);
}

static DRESULT KeyRead(BYTE pdrv,BYTE *buff,uint32_t sector,UINT count) {
    if (keyAddress == 0) return RES_NOTRDY;
    ioOK = false;ioBusy = true;
    if (!tuh_msc_read10(keyAddress,0,buff,sector,(uint16_t)count,IOComplete,0)) {
        ioBusy = false;                                                             // Couldn't start it.
        return RES_ERROR;
    }
    return WaitForIO() ? RES_OK : RES_ERROR;
}

static DRESULT KeyWrite(BYTE pdrv,const BYTE *buff,uint32_t sector,UINT count) {
    if (keyAddress == 0) return RES_NOTRDY;
    ioOK = false;ioBusy = true;
    if (!tuh_msc_write10(keyAddress,0,buff,sector,(uint16_t)count,IOComplete,0)) {
        ioBusy = false;                                                             // Couldn't start it.
        return RES_ERROR;
    }
    return WaitForIO() ? RES_OK : RES_ERROR;
}

static DRESULT KeyIOControl(BYTE pdrv,BYTE cmd,void *buff) {
    if (keyAddress == 0) return RES_NOTRDY;
    switch (cmd) {
        case CTRL_SYNC:
            return RES_OK;
        case GET_SECTOR_COUNT:
            *((DWORD *)buff) = (DWORD)tuh_msc_get_block_count(keyAddress,0);
            return RES_OK;
        case GET_SECTOR_SIZE:
            *((WORD *)buff) = (WORD)tuh_msc_get_block_size(keyAddress,0);
            return RES_OK;
        case GET_BLOCK_SIZE:
            *((DWORD *)buff) = 1;                                                   // 1 sector
            return RES_OK;
        default:
            return RES_PARERR;
    }
}

static const ff_diskio_impl_t keyDriver = {
    .init = KeyInitialise,.status = KeyStatus,.read = KeyRead,.write = KeyWrite,.ioctl = KeyIOControl };

/**
 * @brief      Start the USB, wait for the key, and mount it.
 *
 * @return     true if it is mounted.
 */
bool STGMount(void) {
    USBInitialise();
    uint32_t timeOut = COMClock() + USBKEY_WAIT;
    while (!keyReady && COMClock() < timeOut) COMUpdate();
    if (!keyReady) return false;
    ff_diskio_register(STG_PDRV,&keyDriver);
    if (f_mount(&keyVolume,STG_DRIVE,1) != FR_OK) {
        LOG("USB key file system mount failed");
        return false;
    }
    return true;
}

#endif
