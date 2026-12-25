// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      sdcard.c
//      Purpose :   The microSD card : native 4 bit SDMMC, mounted as FatFs drive 0.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      ESP-IDF mounts it (esp_vfs_fat_sdmmc_mount), which makes it FatFs drive 0, the
//      default, so the file layer's FatFs calls use it with no drive in their names. (It
//      is also mounted as /sd for the C library's file functions, which the library does
//      not use.) This follows Olimex's board demo, which tries the mount three times.
//
// *******************************************************************************************
// *******************************************************************************************

#include "storage_module.h"
#include "storage_module_local.h"

#if USESDCARD

#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "driver/sdmmc_host.h"
#include "sdmmc_cmd.h"
#include "esp_vfs_fat.h"
#include "sd_pwr_ctrl_by_on_chip_ldo.h"
#include "esp_log.h"
#include "esp_heap_caps.h"

#define SD_MOUNT_POINT  "/sd"
#define SD_ATTEMPTS     (3)

static sdmmc_card_t *card = NULL;

/**
 * @brief      Log why the card can't be read : FATFS only says that it can't.
 */
void STGReportError(void) {
    static bool said = false;
    if (said || card == NULL) return;
    uint8_t *sector = heap_caps_malloc(512,MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    const esp_err_t status = sdmmc_get_status(card);
    const esp_err_t err = (sector == NULL) ? ESP_ERR_NO_MEM : sdmmc_read_sectors(card,sector,0,1);
    printf("The SD card : status %s, reading %s. %u for DMA, %u together\n",esp_err_to_name(status),esp_err_to_name(err),
        (unsigned)heap_caps_get_free_size(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL),(unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL));
    heap_caps_free(sector);
    said = true;
}

/**
 * @brief      Power the card and mount it.
 *
 * @return     true if it is mounted.
 */
bool STGMount(void) {
    gpio_config_t io = { .pin_bit_mask = 1ULL << SD_POWER_GPIO,.mode = GPIO_MODE_OUTPUT };
    gpio_config(&io);                                                               // Power the card.
    gpio_set_level(SD_POWER_GPIO,0);
    vTaskDelay(pdMS_TO_TICKS(100));

    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    host.max_freq_khz = SD_FREQUENCY_KHZ;
    sd_pwr_ctrl_handle_t ldo = NULL;                                                // The card's I/O power.
    sd_pwr_ctrl_ldo_config_t ldoConfig = { .ldo_chan_id = SD_LDO_CHANNEL };
    esp_log_level_set("ldo",ESP_LOG_ERROR);                                         // It is made at 0V, which it warns
    esp_err_t err = sd_pwr_ctrl_new_on_chip_ldo(&ldoConfig,&ldo);                   // of, before SDMMC sets it.
    esp_log_level_set("ldo",ESP_LOG_INFO);
    if (err != ESP_OK) { ERROR("SD LDO");return false; }
    host.pwr_ctrl_handle = ldo;

    sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
    slot.width = 4;
    slot.clk = SD_CLK_GPIO;slot.cmd = SD_CMD_GPIO;
    slot.d0 = SD_D0_GPIO;slot.d1 = SD_D1_GPIO;slot.d2 = SD_D2_GPIO;slot.d3 = SD_D3_GPIO;
    slot.flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;

    esp_vfs_fat_sdmmc_mount_config_t mountConfig = {
        .format_if_mount_failed = false,.max_files = 4,.allocation_unit_size = 16 * 1024 };
    for (int attempt = 0;attempt < SD_ATTEMPTS;attempt++) {
        if (esp_vfs_fat_sdmmc_mount(SD_MOUNT_POINT,&host,&slot,&mountConfig,&card) == ESP_OK) {
            LOG("SD card : %s, %u MB",card->cid.name,
                    (unsigned)((uint64_t)card->csd.capacity * card->csd.sector_size / (1024 * 1024)));
            return true;
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    return false;
}

#endif
