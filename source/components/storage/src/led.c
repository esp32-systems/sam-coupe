// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      led.c
//      Purpose :   Flashes the board's LED while something loads
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "driver/gpio.h"
#include "esp_timer.h"
#include "storage_module.h"
#include "storage_module_local.h"

#define LED_GPIO            (2)                                                     // The green one, lit when it is low.
#define LED_CHANGE_MS       (60)                                                    // On for this long, then off.
#define LED_CHANGES         (4)                                                     // It goes on for this many more.

static volatile int changesLeft = 0;

/**
 * @brief      Something is loading. Called for every read of a file, and by a machine while
 *             its tape or disk is turning. It costs nothing.
 */
void STGLoading(void) { changesLeft = LED_CHANGES; }

static void _Change(void *unused) {
    static bool lit = false;
    const bool wasLit = lit;
    lit = changesLeft > 0 && !lit;
    if (changesLeft > 0) changesLeft = changesLeft - 1;
    if (lit != wasLit) gpio_set_level(LED_GPIO,lit ? 0 : 1);
}

/**
 * @brief      Start it, not lit.
 */
void STGStartLED(void) {
    gpio_set_level(LED_GPIO,1);
    const gpio_config_t io = { .pin_bit_mask = 1ULL << LED_GPIO,.mode = GPIO_MODE_OUTPUT };
    gpio_config(&io);
    const esp_timer_create_args_t how = { .callback = _Change,.name = "led" };
    esp_timer_handle_t timer;
    if (esp_timer_create(&how,&timer) == ESP_OK) esp_timer_start_periodic(timer,LED_CHANGE_MS * 1000);
}
