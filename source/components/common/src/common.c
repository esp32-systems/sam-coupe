// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      common.c
//      Purpose :   Common code
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdarg.h>
#include "common_module.h"
#include "common_module_local.h"
#include "driver/gptimer.h"
#include "riscv/csr.h"
#include "esp_ipc.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "esp_log.h"
#include "driver/i2c_master.h"
#include "driver/uart.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>

static COMUPDATEFUNCTION updateFunctions[MAX_UPDATE_FUNCS];                         // Update functions
static uint32_t updateFunctionCount = 0;
#define MAX_TASKS   (24)                                                            // For COMGetTaskTimes()
static i2c_master_bus_handle_t i2cBus = NULL;                                       // Created when first wanted.

/**
 * @brief      The ESP-IDF entry point : runs the application, in the main task (core 0).
 */
void app_main(void) {
    COMInitialise();
    MAINPROGRAM();
}

/**
 * @brief      Common initialise code.
 */
void COMInitialise(void) {
    static bool isInitialised = false;                                              // Only initialise once.
    if (isInitialised) return;
    isInitialised = true;
    updateFunctionCount = 0;                                                        // No defined update functions
    usb_serial_jtag_driver_config_t config = USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT();
    config.rx_buffer_size = 16384;config.tx_buffer_size = 8192;                     // Room for control.py's commands.
    usb_serial_jtag_driver_install(&config);                                        // Buffered USB Serial/JTAG, so that
    usb_serial_jtag_vfs_use_driver();                                               // bytes can be read without waiting.
}

/**
 * @brief      This allows the runtime version to stop, when false it will exit.
 *             On the board, this is an infinite loop
 *
 * @return     true if running.
 */
bool COMAppRunning(void) {
    return true;                                                                    // So we are always running.
}

/**
 * @brief      Send a byte over the serial link : the USB-C port the log uses, as it is,
 *             with no CR added.
 *
 * @param[in]  byte  The byte.
 */
void COMSerialWrite(uint8_t byte) {
    fflush(stdout);                                                                 // After anything logged before it.
    usb_serial_jtag_write_bytes(&byte,1,0);
}

/**
 * @brief      Send bytes over the serial link, waiting for room for them, but not more
 *             than a second (nothing may be reading them). They go in pieces : the driver
 *             won't take more than its buffer holds at once.
 *
 * @param[in]  data   The bytes
 * @param[in]  count  How many
 */
void COMSerialWriteBlock(const uint8_t *data,int count) {
    fflush(stdout);
    uint32_t start = COMClock();
    while (count > 0 && COMClock() - start < 1000) {
        int sent = usb_serial_jtag_write_bytes(data,(count > 1024) ? 1024 : count,pdMS_TO_TICKS(20));
        if (sent > 0) { data += sent;count -= sent; }
    }
}

static bool loggingOn = true;
static vprintf_like_t espLogger = NULL;

static int _NoLog(const char *format,va_list args) {
    return 0;
}

/**
 * @brief      Turn the log (LOG() and ESP-IDF's own) on or off. It is turned off while a
 *             program on the PC uses the serial link, so the two don't mix.
 *
 * @param[in]  on    true for on
 */
void COMSetLogging(bool on) {
    if (on == loggingOn) return;
    loggingOn = on;
    if (on) {
        esp_log_set_vprintf(espLogger);
    } else {
        fflush(stdout);
        espLogger = esp_log_set_vprintf(_NoLog);
    }
}

/**
 * @return     The next byte received on the serial link, or -1 if none has been.
 */
int COMSerialRead(void) {
    uint8_t byte;
    return (usb_serial_jtag_read_bytes(&byte,1,0) == 1) ? byte : -1;
}

// *******************************************************************************************
//
//      The UART : UART0, on the UEXT connector (pin 3 TXD GPIO37, pin 4 RXD GPIO38, 3.3V).
//      Installed the first time it is set up.
//
// *******************************************************************************************

#define UART_PORT   UART_NUM_0
#define UART_TXD    37
#define UART_RXD    38
#define UART_BUFFER 4096

static bool uartReady = false;

/**
 * @brief      Set the UART's speed and format (one stop bit).
 *
 * @param[in]  baud      Bits a second
 * @param[in]  dataBits  5 to 8
 * @param[in]  parity    0 none, 1 odd, 2 even
 */
void COMUartSetup(int baud,int dataBits,int parity) {
    static const uart_word_length_t lengths[] = { UART_DATA_5_BITS,UART_DATA_6_BITS,UART_DATA_7_BITS,UART_DATA_8_BITS };
    static const uart_parity_t parities[] = { UART_PARITY_DISABLE,UART_PARITY_ODD,UART_PARITY_EVEN };
    if (baud < 50) baud = 50;
    if (dataBits < 5 || dataBits > 8) dataBits = 8;
    uart_config_t config = {
        .baud_rate = baud,.data_bits = lengths[dataBits - 5],.parity = parities[parity % 3],
        .stop_bits = UART_STOP_BITS_1,.flow_ctrl = UART_HW_FLOWCTRL_DISABLE,.source_clk = UART_SCLK_DEFAULT
    };
    if (!uartReady) {
        if (uart_driver_install(UART_PORT,UART_BUFFER,UART_BUFFER,0,NULL,0) != ESP_OK) return;
        uart_set_pin(UART_PORT,UART_TXD,UART_RXD,UART_PIN_NO_CHANGE,UART_PIN_NO_CHANGE);
        uartReady = true;
    }
    uart_param_config(UART_PORT,&config);
}

/**
 * @brief      Send a byte on the UART.
 *
 * @param[in]  byte  The byte
 *
 * @return     false if it couldn't be : no room, or not set up.
 */
bool COMUartWrite(uint8_t byte) {
    if (!uartReady) return false;
    size_t waiting = 0;
    uart_get_tx_buffer_free_size(UART_PORT,&waiting);
    if (waiting < 1) return false;
    return uart_write_bytes(UART_PORT,&byte,1) == 1;
}

/**
 * @return     The next byte received on the UART, or -1 if none has been.
 */
int COMUartRead(void) {
    if (!uartReady) return -1;
    uint8_t byte;
    return (uart_read_bytes(UART_PORT,&byte,1,0) == 1) ? byte : -1;
}

/**
 * @brief      Print string on debug log.
 *
 * @param      format     Format string
 * @param[in]  <unnamed>  Data for format string.
 */
void COMPrint(char *format,...) {
    char buf[128];
    va_list args;
    va_start(args, format);
    vsnprintf(buf, 128, format, args);
    COMWrite(buf);COMWrite("\n");
    va_end(args);
}

/**
 * @brief      Write a string to the log.
 *
 * @param      s     string to write.
 */
void COMWrite(char *s) {
    if (!loggingOn) return;
    printf("%s",s);
    fflush(stdout);
}

/**
 * @brief      Report an error
 *
 * @param      msg       Error message
 * @param[in]  line      Line number
 * @param      fileName  Source file
 */
void COMError(char *msg,int line,char *fileName) {
    COMPrint("[ERROR] %s (%s:%d)",msg,fileName,line);
}

/**
 * @brief      Return the system clock
 *
 * @return     Elapsed time in milliseconds
 */
uint32_t COMClock(void) {
    return (uint32_t)(esp_timer_get_time() / 1000);
}

/**
 * @brief      Get elapsed time since start, in microseconds
 *
 * @return     time in 1MHz ticks
 */
uint64_t COMClockMicroseconds(void) {
    return (uint64_t)esp_timer_get_time();
}

/**
 * @brief      Delay for a given time period, updating in the background.
 *
 * @param[in]  ms    The milliseconds
 */
void COMWait(uint32_t ms) {
    uint32_t endTime = COMClock() + ms;
    while (COMClock() < endTime && COMAppRunning()) {
        COMUpdate();
    }
}

/**
 * @brief      Register an update function
 *
 * @param[in]  updateFunc  Update function to register
 */
void COMAddUpdateFunction(COMUPDATEFUNCTION updateFunc) {
    if (updateFunctionCount < MAX_UPDATE_FUNCS) {
        updateFunctions[updateFunctionCount++] = updateFunc;
    }
}

/**
 * @brief      Update all registered updateable modules.
 */
void COMUpdate(void) {
    for (int i = 0;i < updateFunctionCount;i++) {
        (*updateFunctions[i])();
    }
}

/**
 * @brief      Get an approximation of the amount of free system memory.
 *
 * @return     Free internal (on chip) memory in bytes.
 */
uint32_t COMGetFreeSystemMemory(void) {
    return heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
}

/**
 * @brief      What each task has run for since the last call, by FreeRTOS's count. That is
 *             added to when a task gives way to another, so it is wrong for the main task,
 *             which hardly does. The idle tasks, IDLE0 and IDLE1, are included.
 *
 * @param      times  Filled in
 * @param[in]  max    How many there is room for
 *
 * @return     How many there are.
 */
int COMGetTaskTimes(COMTASKTIME *times,int max) {
    static TaskStatus_t tasks[MAX_TASKS];
    static struct { UBaseType_t number;uint32_t count; } last[MAX_TASKS],now[MAX_TASKS];
    int count = uxTaskGetSystemState(tasks,MAX_TASKS,NULL);                         // (0 if there are more than that.)
    memset(now,0,sizeof(now));
    for (int i = 0;i < count;i++) {
        uint32_t before = 0;
        for (int j = 0;j < MAX_TASKS;j++) if (last[j].number == tasks[i].xTaskNumber) before = last[j].count;
        now[i].number = tasks[i].xTaskNumber;now[i].count = tasks[i].ulRunTimeCounter;
        if (i < max) {
            snprintf(times[i].name,sizeof(times[i].name),"%s",tasks[i].pcTaskName);
            times[i].core = (tasks[i].xCoreID == 0 || tasks[i].xCoreID == 1) ? tasks[i].xCoreID : -1;
            times[i].us = now[i].count - before;
        }
    }
    memcpy(last,now,sizeof(last));
    return (count < max) ? count : max;
}

/**
 * @brief      Get Platform Name
 *
 * @return     Platform Name
 */
char *COMPlatformName(void) {
    return "ESP32-P4";
}

/**
 * @brief      The command line : the board has none.
 */
int COMArgumentCount(void) {
    return 0;
}

char *COMArgument(int n) {
    return NULL;
}

/**
 * @brief      Get the board's I2C bus, creating it the first time.
 *
 * @return     The bus, an i2c_master_bus_handle_t.
 */
void *COMGetI2CBus(void) {
    if (i2cBus == NULL) {
        i2c_master_bus_config_t config = {
            .clk_source = I2C_CLK_SRC_DEFAULT,
            .i2c_port = I2C_PORT,
            .sda_io_num = I2C_SDA_GPIO,
            .scl_io_num = I2C_SCL_GPIO,
            .flags.enable_internal_pullup = true,
        };
        if (i2c_new_master_bus(&config,&i2cBus) != ESP_OK) ERROR("I2C bus");
    }
    return i2cBus;
}

//
//      Where the time goes : a timer's interrupt keeps the address that was being run, on one of the
//      cores. control.py's profile finds the functions.
//
#define MOST_SAMPLES    (8192)

static uint32_t *samples = NULL;
static volatile int sampleCount = 0;

static bool IRAM_ATTR _Sample(gptimer_handle_t timer,const gptimer_alarm_event_data_t *event,void *arg) {
    if (sampleCount < MOST_SAMPLES) samples[sampleCount++] = RV_READ_CSR(mepc);
    return false;
}

static void _StartSampling(void *arg) {                                             // (On the core to be watched)
    static gptimer_handle_t timers[2] = { NULL,NULL };
    const int us = (intptr_t)arg;
    const int core = xPortGetCoreID();
    if (timers[1 - core] != NULL) gptimer_set_alarm_action(timers[1 - core],NULL);
    if (timers[core] == NULL) {
        gptimer_config_t config = { .clk_src = GPTIMER_CLK_SRC_DEFAULT,.direction = GPTIMER_COUNT_UP,.resolution_hz = 1000000 };
        gptimer_event_callbacks_t callbacks = { .on_alarm = _Sample };
        if (gptimer_new_timer(&config,&timers[core]) != ESP_OK ||
            gptimer_register_event_callbacks(timers[core],&callbacks,NULL) != ESP_OK ||
            gptimer_enable(timers[core]) != ESP_OK || gptimer_start(timers[core]) != ESP_OK) return;
    }
    gptimer_alarm_config_t alarm = { .alarm_count = us,.reload_count = 0,.flags.auto_reload_on_alarm = true };
    gptimer_set_raw_count(timers[core],0);
    sampleCount = 0;
    gptimer_set_alarm_action(timers[core],&alarm);
}

void COMStartProfile(int core,int us) {
    if (samples == NULL) samples = heap_caps_malloc(MOST_SAMPLES * 4,MALLOC_CAP_SPIRAM);
    if (samples != NULL) esp_ipc_call_blocking(core,_StartSampling,(void *)(intptr_t)us);
}

int COMGetProfile(const uint32_t **where) { *where = samples;return sampleCount; }

