// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      display.c
//      Purpose :   The HDMI display : MIPI DSI to the LT8912B bridge, 1280 x 720 60Hz.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The DSI's DPI controller reads the frame buffer, in PSRAM, by DMA, continually. The
//      CPU writes it through the cache, so lines written must be flushed (DSPFlush) before
//      the DMA sees them.
//
//      Writing PSRAM through the cache is slow, so rows built by the emulator (DSPRowBuffer,
//      DSPRowOutput), in internal RAM, are copied to it by DMA, which doesn't use the CPU.
//      Anything drawing straight to the frame buffer gets it from DSPGetFrameBuffer(), which
//      first waits for the rows queued to be done.
//
// *******************************************************************************************
// *******************************************************************************************

#ifndef RUNTIME                                                                     // The runtime has its own (render.c).

#include <string.h>
#include "display_module.h"
#include "display_module_local.h"
#include "esp_lcd_lt8912b.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_io.h"
#include "esp_ldo_regulator.h"
#include "esp_cache.h"
#include "driver/i2c_master.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_private/gdma.h"
#include "esp_private/gdma_link.h"
#include "hal/cache_ll.h"
#include "esp_timer.h"

static uint8_t *frameBuffer = NULL;

#define ROW_BUFFERS         (6)                                                     // Rows that can be waiting
#define ROW_LINES           (3)                                                     // Up to 3 display lines each
#define ROW_ALIGN           (128)                                                   // What the DMA copies is a multiple
                                                                                    // of this, and starts at one.

//
//      The rows are copied by a GDMA channel pair, memory to memory. Each buffer has its own
//      lists for it, made once : the source is the same line once for each line it goes to, so
//      it is built, and written back from the cache, only once. (esp_async_memcpy() can't do
//      that, and makes and frees its lists for every copy.) They are started one at a time, in
//      order : readyRows is a ring of the buffers to do, from readyTail to readyHead.
//
static int rowPhase;                                                                // What the frame buffer's address is,
                                                                                    // from a multiple of ROW_ALIGN : the
                                                                                    // rows are the same.
static uint8_t *rowMemory;                                                          // ROW_BUFFERS rows of DSP_STRIDE
static gdma_link_list_handle_t rowFrom[ROW_BUFFERS],rowTo[ROW_BUFFERS];             // Their lists
static gdma_channel_handle_t copyFrom,copyTo;                                       // The channels (TX and RX)
static portMUX_TYPE rowLock = portMUX_INITIALIZER_UNLOCKED;                         // For these :
static int readyRows[ROW_BUFFERS];
static uint32_t readyHead = 0,readyTail = 0;                                        // (Counts, ever.)
static bool copying = false;                                                        // The one at readyTail is being done

static QueueHandle_t freeRows = NULL;                                               // Buffers free.
static volatile int rowsWaiting = 0;                                                // Given out, and not yet copied.
static volatile bool cacheStale = false;                                            // The DMA has written since the
                                                                                    // cache was last invalidated.
static void IRAM_ATTR _CopyNext(void) {                                             // Start the next, if there is one and
    if (copying || readyTail == readyHead) return;                                  // none is being done (with rowLock).
    copying = true;
    int n = readyRows[readyTail % ROW_BUFFERS];
    gdma_start(copyTo,gdma_link_get_head_addr(rowTo[n]));
    gdma_start(copyFrom,gdma_link_get_head_addr(rowFrom[n]));
}

static bool IRAM_ATTR _RowCopied(gdma_channel_handle_t channel,gdma_event_data_t *event,void *user) {
    BaseType_t woken = pdFALSE;
    portENTER_CRITICAL_ISR(&rowLock);
    uint8_t *row = rowMemory + readyRows[readyTail % ROW_BUFFERS] * DSP_STRIDE;
    readyTail++;
    copying = false;
    _CopyNext();
    portEXIT_CRITICAL_ISR(&rowLock);
    xQueueSendFromISR(freeRows,&row,&woken);
    __atomic_sub_fetch(&rowsWaiting,1,__ATOMIC_SEQ_CST);
    return woken == pdTRUE;
}

static void _StartRowCopier(void) {
    gdma_channel_alloc_config_t from = { .direction = GDMA_CHANNEL_DIRECTION_TX,.flags.reserve_sibling = 1 };
    if (gdma_new_axi_channel(&from,&copyFrom) != ESP_OK) ERROR("Display DMA");
    gdma_channel_alloc_config_t to = { .direction = GDMA_CHANNEL_DIRECTION_RX,.sibling_chan = copyFrom };
    if (gdma_new_axi_channel(&to,&copyTo) != ESP_OK) ERROR("Display DMA");

    uint32_t freeTriggers = 0;                                                      // Joined, memory to memory.
    gdma_get_free_m2m_trig_id_mask(copyFrom,&freeTriggers);
    if (freeTriggers == 0) ERROR("Display DMA");
    gdma_trigger_t trigger = GDMA_MAKE_TRIGGER(GDMA_TRIG_PERIPH_M2M,0);
    trigger.instance_id = __builtin_ctz(freeTriggers);
    if (gdma_connect(copyTo,trigger) != ESP_OK || gdma_connect(copyFrom,trigger) != ESP_OK) ERROR("Display DMA");

    gdma_strategy_config_t strategy = { .owner_check = false,.auto_update_desc = false,.eof_till_data_popped = true };
    gdma_transfer_config_t transfer = { .max_data_burst_size = ROW_ALIGN,.access_ext_mem = true };
    gdma_rx_event_callbacks_t callbacks = { .on_recv_eof = _RowCopied };
    if (gdma_apply_strategy(copyFrom,&strategy) != ESP_OK || gdma_apply_strategy(copyTo,&strategy) != ESP_OK ||
        gdma_config_transfer(copyFrom,&transfer) != ESP_OK || gdma_config_transfer(copyTo,&transfer) != ESP_OK ||
        gdma_register_rx_event_callbacks(copyTo,&callbacks,NULL) != ESP_OK) ERROR("Display DMA");

    freeRows = xQueueCreate(ROW_BUFFERS,sizeof(uint8_t *));
    rowPhase = (uintptr_t)frameBuffer & (ROW_ALIGN - 1);
    rowMemory = heap_caps_aligned_alloc(ROW_ALIGN,ROW_BUFFERS * DSP_STRIDE + ROW_ALIGN,MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA | MALLOC_CAP_8BIT);
    if (freeRows == NULL || rowMemory == NULL) ERROR("Display rows");
    rowMemory += rowPhase;
    if (rowPhase != 0) LOG("The frame buffer isn't lined up : %p",frameBuffer);
    gdma_link_list_config_t list = { .num_items = ROW_LINES,.item_alignment = 8 };  // (8 : the AXI DMA's.)
    for (int i = 0;i < ROW_BUFFERS;i++) {
        if (gdma_new_link_list(&list,&rowFrom[i]) != ESP_OK || gdma_new_link_list(&list,&rowTo[i]) != ESP_OK) ERROR("Display rows");
        uint8_t *row = rowMemory + i * DSP_STRIDE;
        xQueueSend(freeRows,&row,0);
    }
}

static void (*waitForRows)(void) = NULL;

/**
 * @brief      Set what DSPGetFrameBuffer() calls first : it should wait until any rows still
 *             to be output (by another task) have been.
 */
void DSPSetWait(void (*wait)(void)) {
    waitForRows = wait;
}

/**
 * @return     A row to build (DSP_STRIDE bytes, internal RAM), for DSPRowOutput() : waits
 *             for one to be free.
 */
uint8_t *DSPRowBuffer(void) {
    uint8_t *row;
    xQueueReceive(freeRows,&row,portMAX_DELAY);
    __atomic_add_fetch(&rowsWaiting,1,__ATOMIC_SEQ_CST);
    return row;
}

//
//      In a list each line has four words : its flags and length, its address, the next, and one not used.
//      gdma_link_mount_buffers() checks everything each time, which takes longer than the rest of this.
//
#define LIST_WORDS          (4)

static int listRows[ROW_BUFFERS];                                                   // Lines each one's lists are made for,
static int listFrom[ROW_BUFFERS],listSize[ROW_BUFFERS];                             // and which bytes of them
static volatile uint32_t *rowGoes[ROW_BUFFERS];                                     // Where the first line's address is

static void _MakeLists(int n,uint8_t *row,int first,int size,int rows) {
    gdma_buffer_mount_config_t from[ROW_LINES] = { 0 },to[ROW_LINES] = { 0 };       // The same line, to each of its lines
    for (int r = 0;r < rows;r++) {
        from[r].buffer = row + first;
        to[r].buffer = frameBuffer + r * DSP_STRIDE + first;
        from[r].length = to[r].length = size;
        from[r].buffer_alignment = to[r].buffer_alignment = ROW_ALIGN;
    }
    from[rows-1].flags.mark_eof = 1;
    from[rows-1].flags.mark_final = to[rows-1].flags.mark_final = GDMA_FINAL_LINK_TO_NULL;
    if (gdma_link_mount_buffers(rowFrom[n],0,from,rows,NULL) != ESP_OK ||
        gdma_link_mount_buffers(rowTo[n],0,to,rows,NULL) != ESP_OK) ERROR("Display row");
    rowGoes[n] = (volatile uint32_t *)CACHE_LL_L2MEM_NON_CACHE_ADDR(gdma_link_get_head_addr(rowTo[n])) + 1;
    for (int r = 0;r < rows;r++) {                                                  // Is it laid out as it's thought to be ?
        if (rowGoes[n][r * LIST_WORDS] != (uint32_t)to[r].buffer) ERROR("Display lists");
    }
    listRows[n] = rows;listFrom[n] = first;listSize[n] = size;
}

/**
 * @brief      Copy a row built (from DSPRowBuffer()) to the frame buffer, by DMA, which
 *             doesn't use the CPU or the cache. Only the picture is copied, as the PSRAM is what
 *             limits this : the rest of the line stays as it was (a few pixels each side, up to a
 *             multiple of ROW_ALIGN bytes, are made black). The row is given back when the copy
 *             is done.
 *
 * @param      row    The row
 * @param[in]  x      The first byte (of DSP_STRIDE) of the picture
 * @param[in]  width  How many bytes
 * @param[in]  y      The first line it goes to
 * @param[in]  rows   How many lines (each the same, up to 3)
 */
void DSPRowOutput(uint8_t *row,int x,int width,int y,int rows) {
    int first = ((x + rowPhase) & ~(ROW_ALIGN - 1)) - rowPhase;
    int end = ((x + width + rowPhase + ROW_ALIGN - 1) & ~(ROW_ALIGN - 1)) - rowPhase;
    if (first < 0) first += ROW_ALIGN;                                              // Never outside the line : what is there isn't
    if (end > DSP_STRIDE) end -= ROW_ALIGN;                                         // ours.
    if (x > first) memset(row + first,0,x - first);
    if (x + width < end) memset(row + x + width,0,end - x - width);
    cacheStale = true;
    esp_cache_msync(row + first,end - first,ESP_CACHE_MSYNC_FLAG_DIR_C2M);
    int n = (row - rowMemory) / DSP_STRIDE;                                         // Usually only where it goes changes.
    if (listRows[n] != rows || listFrom[n] != first || listSize[n] != end - first) _MakeLists(n,row,first,end - first,rows);
    for (int r = 0;r < rows;r++) rowGoes[n][r * LIST_WORDS] = (uint32_t)(frameBuffer + (y + r) * DSP_STRIDE + first);
    __asm__ __volatile__("fence");
    portENTER_CRITICAL(&rowLock);
    readyRows[readyHead++ % ROW_BUFFERS] = n;
    _CopyNext();
    portEXIT_CRITICAL(&rowLock);
}

/**
 * @brief      Have the frame buffer start on a multiple of ROW_ALIGN, so that whole lines can be copied to it.
 *
 *             The panel's driver allocates it, on any multiple of 64. So find where it will be, and if that is
 *             no good, use up a little memory so that it goes somewhere else.
 */
#define FILLER              (64 * 1024 + 48)                                        // Too big for the pieces (up to 64K) at the
                                                                                    // ends of the program, or it moves nothing.
static void _LineUpFrameBuffer(void) {
    for (int i = 0;i < 16;i++) {                                                    // (Asked for just as the driver does.)
        void *p = heap_caps_malloc(DSP_STRIDE * DSP_HEIGHT,MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT | MALLOC_CAP_DMA);
        if (p == NULL) return;
        const bool good = ((uintptr_t)p & (ROW_ALIGN - 1)) == 0;
        heap_caps_free(p);
        if (good) return;
        if (heap_caps_malloc(FILLER + i * 16,MALLOC_CAP_SPIRAM) == NULL) return;    // (Never freed)
    }
}

/**
 * @brief      Create an LT8912B register interface on the board's I2C bus.
 *
 * @param[in]  address  I2C address (the bridge has three : main, CEC/DSI, AVI)
 *
 * @return     The interface.
 */
static esp_lcd_panel_io_handle_t _CreateIO(int address) {
    esp_lcd_panel_io_handle_t io = NULL;
    esp_lcd_panel_io_i2c_config_t config = LT8912B_IO_CFG(LT8912B_I2C_HZ,address);
    if (esp_lcd_new_panel_io_i2c((i2c_master_bus_handle_t)COMGetI2CBus(),&config,&io) != ESP_OK) ERROR("LT8912B I2C");
    return io;
}

/**
 * @brief      Start the display : power the DSI PHY, set up the bus and the bridge, and
 *             clear the frame buffer.
 */
static int refresh = 60;
static uint32_t syncAt = 0;                                                         // The low half of the time

void DSPSetRefresh(int hertz) { refresh = (hertz == 50) ? 50 : 60; }
int DSPGetRefresh(void) { return refresh; }

static bool IRAM_ATTR _Sync(esp_lcd_panel_handle_t panel,esp_lcd_dpi_panel_event_data_t *data,void *context) {
    __atomic_store_n(&syncAt,(uint32_t)esp_timer_get_time(),__ATOMIC_RELEASE);
    return false;
}

bool DSPGetSync(uint64_t *at,uint32_t *period) {
    const uint32_t when = __atomic_load_n(&syncAt,__ATOMIC_ACQUIRE);
    if (when == 0) return false;
    const uint64_t now = esp_timer_get_time();
    *at = now - (uint32_t)((uint32_t)now - when);
    *period = (refresh == 50) ? 2112 * 756 / 80 : LT8912B_1280X720_HTOTAL * 741 / 80;
    return true;
}

void DSPInitialise(void) {                                                          // (Its interrupts are on the core
    static bool isInitialised = false;                                              // it is called on.) Only once.
    if (isInitialised) return;
    isInitialised = true;

    esp_ldo_channel_handle_t ldo = NULL;                                            // Power the DSI PHY.
    esp_ldo_channel_config_t ldoConfig = { .chan_id = DSI_PHY_LDO_CHANNEL,.voltage_mv = DSI_PHY_LDO_MV };
    if (esp_ldo_acquire_channel(&ldoConfig,&ldo) != ESP_OK) ERROR("DSI LDO");

    esp_lcd_dsi_bus_handle_t dsiBus = NULL;                                         // The DSI bus (and its PHY).
    esp_lcd_dsi_bus_config_t busConfig = {
        .bus_id = 0,
        .num_data_lanes = DSI_LANES,
        .phy_clk_src = 0,                                                           // Default.
        .lane_bit_rate_mbps = DSI_LANE_MBPS,
    };
    if (esp_lcd_new_dsi_bus(&busConfig,&dsiBus) != ESP_OK) ERROR("DSI bus");

    esp_lcd_panel_lt8912b_io_t io = {                                               // The bridge's registers.
        .main = _CreateIO(LT8912B_IO_I2C_MAIN_ADDRESS),
        .cec_dsi = _CreateIO(LT8912B_IO_I2C_CEC_ADDRESS),
        .avi = _CreateIO(LT8912B_IO_I2C_AVI_ADDRESS),
    };

    esp_lcd_dpi_panel_config_t dpiConfig = LT8912B_1280x720_PANEL_60HZ_DPI_CONFIG_WITH_FBS(1);
    esp_lcd_panel_lt8912b_video_timing_t timing = ESP_LCD_LT8912B_VIDEO_TIMING_1280x720_60Hz();
    if (refresh == 50) {
        timing = (esp_lcd_panel_lt8912b_video_timing_t)ESP_LCD_LT8912B_VIDEO_TIMING_1280x720_50Hz();
        dpiConfig.video_timing.hsync_front_porch = timing.hfp;dpiConfig.video_timing.hsync_pulse_width = timing.hs;
        dpiConfig.video_timing.hsync_back_porch = timing.hbp;dpiConfig.video_timing.vsync_front_porch = timing.vfp;
        dpiConfig.video_timing.vsync_pulse_width = timing.vs;dpiConfig.video_timing.vsync_back_porch = timing.vbp;
    }
    lt8912b_vendor_config_t vendorConfig = {
        .mipi_config = { .dsi_bus = dsiBus,.dpi_config = &dpiConfig,.lane_num = DSI_LANES },
        .video_timing = timing,
    };
    esp_lcd_panel_dev_config_t panelConfig = {
        .bits_per_pixel = 24,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .reset_gpio_num = -1,
        .vendor_config = &vendorConfig,
    };
    esp_lcd_panel_handle_t panel = NULL;
    _LineUpFrameBuffer();
    if (esp_lcd_new_panel_lt8912b(&io,&panelConfig,&panel) != ESP_OK) ERROR("LT8912B panel");
    if (esp_lcd_panel_reset(panel) != ESP_OK) ERROR("LT8912B reset");
    if (esp_lcd_panel_init(panel) != ESP_OK) ERROR("LT8912B init");

    void *fb = NULL;
    if (esp_lcd_dpi_panel_get_frame_buffer(panel,1,&fb) != ESP_OK) ERROR("Frame buffer");
    frameBuffer = (uint8_t *)fb;
    const esp_lcd_dpi_panel_event_callbacks_t events = { .on_vsync = _Sync };
    if (esp_lcd_dpi_panel_register_event_callbacks(panel,&events,NULL) != ESP_OK) LOG("The display's frames can't be followed");
    memset(frameBuffer,0,DSP_STRIDE * DSP_HEIGHT);
    DSPFlush(0,DSP_HEIGHT);
    _StartRowCopier();
}

/**
 * @return     The frame buffer : DSP_HEIGHT lines of DSP_STRIDE bytes, 3 bytes a pixel
 *             (blue, green, red).
 */
uint8_t *DSPGetFrameBuffer(void) {
    if (waitForRows != NULL) waitForRows();                                         // Those not given to the DMA yet.
    while (__atomic_load_n(&rowsWaiting,__ATOMIC_SEQ_CST) != 0) vTaskDelay(1);      // Rows first : they would draw over.
    if (cacheStale) {                                                               // The DMA wrote : what the cache has
        cacheStale = false;                                                         // of it is old.
        esp_cache_msync(frameBuffer,DSP_STRIDE * DSP_HEIGHT,ESP_CACHE_MSYNC_FLAG_DIR_M2C);
    }
    return frameBuffer;
}

/**
 * @brief      Write lines from the cache to the frame buffer, so that they are shown.
 *
 * @param[in]  y      First line
 * @param[in]  lines  Number of lines
 */
void DSPFlush(int y,int lines) {
    if (y < 0) { lines += y;y = 0; }
    if (y + lines > DSP_HEIGHT) lines = DSP_HEIGHT - y;
    if (lines <= 0 || frameBuffer == NULL) return;
    esp_cache_msync(frameBuffer + y * DSP_STRIDE,lines * DSP_STRIDE,
                    ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_UNALIGNED);
}

#endif
