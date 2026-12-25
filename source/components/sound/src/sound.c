// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      sound.c
//      Purpose :   Audio output : the ES8311 codec, fed over I2S by a task on core 1, which
//                  gets each block of samples from the sound source, adds the beep and any
//                  samples playing, and writes it to the I2S DMA (which paces it). The codec
//                  (and the jack) is mono, so left and right are mixed.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#ifndef RUNTIME                                                                     // The runtime has its own, using SDL.

#include <string.h>
#include "sound_module.h"
#include "sound_module_local.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "driver/i2s_std.h"
#include "esp_codec_dev.h"
#include "esp_codec_dev_defaults.h"

static volatile SNDSOURCEFUNCTION soundSource = NULL;
static volatile bool muted = false;                                                 // Silent, the source not called.
static esp_codec_dev_handle_t codec = NULL;
static int16_t recent[SOUND_RECENT * 2];                                            // The last played, a ring
static volatile int recentNext = 0;

/**
 * @brief      Returns the sample rate of the output
 *
 * @return     Samples a second
 */
int SNDGetSampleFrequency(void) {
    return SOUND_SAMPLE_RATE;
}

/**
 * @brief      Set what is played.
 *
 * @param[in]  source  The sound source, or NULL for silence.
 */
void SNDSetSource(SNDSOURCEFUNCTION source) {
    soundSource = source;
}

/**
 * @brief      The last sound played, for tests : exactly what went to the hardware.
 *
 * @param      stereo  SOUND_RECENT pairs of samples
 */
void SNDGetRecent(int16_t *stereo) {
    int start = recentNext;                                                         // (A sample or two may be newer.)
    for (int i = 0;i < SOUND_RECENT * 2;i++) stereo[i] = recent[(start + i) % (SOUND_RECENT * 2)];
}

/**
 * @brief      Mute the sound, not calling the source (its time stands still), or start it
 *             again.
 *
 * @param[in]  mute  true to mute
 */
void SNDMute(bool mute) {
    muted = mute;
}

/**
 * @brief      Set the output volume.
 *
 * @param[in]  volume  0 (silent) to 100
 */
void SNDSetVolume(int volume) {
    if (codec != NULL) esp_codec_dev_set_out_vol(codec,(volume < 0) ? 0 : (volume > 100 ? 100 : volume));
}

/**
 * @brief      The sound task : makes each block of samples and writes it to the codec, for
 *             ever. Writing waits while the DMA buffers are full, so it runs at the sample rate.
 *
 * @param      arg   Not used
 */
static void _SoundTask(void *arg) {
    static int16_t block[SOUND_BLOCK * 2];
    while (true) {
        SNDSOURCEFUNCTION source = soundSource;
        if (source != NULL && !muted) {
            source(block,SOUND_BLOCK);
        } else {
            memset(block,0,sizeof(block));
        }
        for (int i = 0;i < SOUND_BLOCK;i++) {                                       // The samples and the beep, over it.
            _SNDSampleMix(&block[i*2],&block[i*2+1]);
            _SNDBeepMix(&block[i*2],&block[i*2+1]);
            int16_t mono = (int16_t)(((int)block[i*2] + (int)block[i*2+1]) / 2);    // The ES8311 is mono : both
            block[i*2] = block[i*2+1] = mono;                                       // channels, mixed, on each slot.
            recent[recentNext] = recent[recentNext+1] = mono;
            recentNext = (recentNext + 2) % (SOUND_RECENT * 2);
        }
        esp_codec_dev_write(codec,block,sizeof(block));
    }
}

/**
 * @brief      Initialise the sound : power and set up the codec, start I2S and the sound
 *             task, silent.
 */
void SNDInitialise(void) {
    static bool isInitialised = false;
    if (isInitialised) return;
    isInitialised = true;

    gpio_config_t io = { .pin_bit_mask = 1ULL << SOUND_POWER_GPIO,.mode = GPIO_MODE_OUTPUT };
    gpio_config(&io);                                                               // Power the codec.
    gpio_set_level(SOUND_POWER_GPIO,1);
    vTaskDelay(pdMS_TO_TICKS(10));

    i2s_chan_handle_t tx = NULL;                                                    // I2S, the P4 the master.
    i2s_chan_config_t chanConfig = I2S_CHANNEL_DEFAULT_CONFIG(SOUND_I2S_PORT,I2S_ROLE_MASTER);
    chanConfig.auto_clear = true;                                                   // Silence if it runs dry.
    if (i2s_new_channel(&chanConfig,&tx,NULL) != ESP_OK) { ERROR("I2S channel");return; }
    i2s_std_config_t stdConfig = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(SOUND_SAMPLE_RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT,I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = SOUND_MCLK_GPIO,.bclk = SOUND_BCLK_GPIO,.ws = SOUND_WS_GPIO,
            .dout = SOUND_DOUT_GPIO,.din = I2S_GPIO_UNUSED,
        },
    };
    if (i2s_channel_init_std_mode(tx,&stdConfig) != ESP_OK) { ERROR("I2S mode");return; }
    i2s_channel_enable(tx);

    audio_codec_i2s_cfg_t i2sConfig = { .port = SOUND_I2S_PORT,.tx_handle = tx };   // The codec's interfaces : data
    const audio_codec_data_if_t *dataIF = audio_codec_new_i2s_data(&i2sConfig);     // (I2S), control (I2C), GPIO.
    audio_codec_i2c_cfg_t i2cConfig = { .addr = ES8311_CODEC_DEFAULT_ADDR,.bus_handle = COMGetI2CBus() };
    const audio_codec_ctrl_if_t *ctrlIF = audio_codec_new_i2c_ctrl(&i2cConfig);
    const audio_codec_gpio_if_t *gpioIF = audio_codec_new_gpio();

    es8311_codec_cfg_t es8311Config = {
        .ctrl_if = ctrlIF,.gpio_if = gpioIF,
        .codec_mode = ESP_CODEC_DEV_WORK_MODE_DAC,
        .pa_pin = -1,                                                               // No amplifier.
        .master_mode = false,.use_mclk = true,
        .hw_gain = { .pa_voltage = 3.3,.codec_dac_voltage = 3.3 },
    };
    const audio_codec_if_t *codecIF = es8311_codec_new(&es8311Config);
    esp_codec_dev_cfg_t devConfig = { .dev_type = ESP_CODEC_DEV_TYPE_OUT,.codec_if = codecIF,.data_if = dataIF };
    codec = esp_codec_dev_new(&devConfig);
    if (codec == NULL) { ERROR("ES8311");return; }

    esp_codec_dev_sample_info_t info = { .sample_rate = SOUND_SAMPLE_RATE,.channel = 2,.bits_per_sample = 16 };
    if (esp_codec_dev_open(codec,&info) != ESP_CODEC_DEV_OK) { ERROR("ES8311 open");return; }
    SNDSetVolume(SOUND_VOLUME);

    xTaskCreatePinnedToCore(_SoundTask,"sound",4096,NULL,SOUND_TASK_PRIORITY,NULL,SOUND_TASK_CORE);
}

#endif
