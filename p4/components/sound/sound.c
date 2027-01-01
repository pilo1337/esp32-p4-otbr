// The speaker of the ESP32-P4-NANO, see sound.h. Pins from the NANO schematic (Waveshare, 2024-10-25): ES8311 on I2C
// GPIO 7 (SDA) / 8 (SCL), address 0x18 (CE pulled low); I2S MCLK 13, SCLK 12, LRCK 10, DSDIN (the P4's data out) 9,
// ASDOUT 11 (unused: no recording); NS4150B enable PA_CTRL on GPIO 53 (R74 10 k pull-down: off until driven).
// The amplifier is on only while a melody plays (esp_codec_dev switches it with the codec's open and close).
#include <math.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "sound.h"

#if OTBR_SOUND_ES8311
#include "driver/i2c_master.h"
#include "driver/i2s_std.h"
#include "esp_codec_dev.h"
#include "esp_codec_dev_defaults.h"
#endif

static const char *TAG = "sound";

#if OTBR_SOUND_ES8311

#define PIN_I2C_SDA 7
#define PIN_I2C_SCL 8
#define PIN_I2S_MCLK 13
#define PIN_I2S_SCLK 12
#define PIN_I2S_LRCK 10
#define PIN_I2S_DOUT 9
#define PIN_PA_CTRL 53

#define SAMPLE_RATE 16000
#define FRAMES 256      // stereo frames per write
#define FADE_MS 4       // ramp at each note's start and end, against clicks
#define GAP_MS 15       // silence at each note's end, so repeated notes stay apart
#define AMPLITUDE 12000 // of 32767: headroom for the codec's volume

static SemaphoreHandle_t s_lock;
static TaskHandle_t s_task;
static esp_codec_dev_handle_t s_dev;
static rtttl_note_t *s_pending; // the next melody, owned by the task once taken
static size_t s_pending_count;
static int s_pending_volume;
static atomic_bool s_abort;
static atomic_bool s_playing;
static int16_t s_sine[256];

static esp_err_t hw_init(void)
{
    i2c_master_bus_handle_t bus;
    const i2c_master_bus_config_t bus_cfg = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = PIN_I2C_SDA,
        .scl_io_num = PIN_I2C_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    esp_err_t err = i2c_new_master_bus(&bus_cfg, &bus);

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "I2C bus: %s", esp_err_to_name(err));
        return err;
    }
    i2s_chan_handle_t tx;
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);

    chan_cfg.auto_clear = true;
    err = i2s_new_channel(&chan_cfg, &tx, NULL);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "I2S channel: %s", esp_err_to_name(err));
        return err;
    }
    const i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(SAMPLE_RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = PIN_I2S_MCLK,
            .bclk = PIN_I2S_SCLK,
            .ws = PIN_I2S_LRCK,
            .dout = PIN_I2S_DOUT,
            .din = I2S_GPIO_UNUSED,
        },
    };
    err = i2s_channel_init_std_mode(tx, &std_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "I2S std mode: %s", esp_err_to_name(err));
        return err;
    }
    audio_codec_i2s_cfg_t i2s_cfg = {.port = I2S_NUM_0, .tx_handle = tx};
    const audio_codec_data_if_t *data_if = audio_codec_new_i2s_data(&i2s_cfg);
    audio_codec_i2c_cfg_t i2c_cfg = {.port = I2C_NUM_0, .addr = ES8311_CODEC_DEFAULT_ADDR, .bus_handle = bus};
    const audio_codec_ctrl_if_t *ctrl_if = audio_codec_new_i2c_ctrl(&i2c_cfg);
    const audio_codec_gpio_if_t *gpio_if = audio_codec_new_gpio();

    if (!data_if || !ctrl_if || !gpio_if) {
        ESP_LOGE(TAG, "codec interfaces");
        return ESP_FAIL;
    }
    es8311_codec_cfg_t es_cfg = {
        .ctrl_if = ctrl_if,
        .gpio_if = gpio_if,
        .codec_mode = ESP_CODEC_DEV_WORK_MODE_DAC,
        .pa_pin = PIN_PA_CTRL,
        .pa_reverted = false,
        .use_mclk = true,
        .hw_gain = {.pa_voltage = 5.0, .codec_dac_voltage = 3.3},
    };
    const audio_codec_if_t *codec_if = es8311_codec_new(&es_cfg);

    if (!codec_if) {
        ESP_LOGE(TAG, "ES8311 did not answer");
        return ESP_FAIL;
    }
    esp_codec_dev_cfg_t dev_cfg = {.dev_type = ESP_CODEC_DEV_TYPE_OUT, .codec_if = codec_if, .data_if = data_if};

    s_dev = esp_codec_dev_new(&dev_cfg);
    if (!s_dev) {
        return ESP_FAIL;
    }
    for (int i = 0; i < 256; i++) {
        s_sine[i] = (int16_t)(AMPLITUDE * sinf(2.0f * (float)M_PI * (float)i / 256.0f));
    }
    ESP_LOGI(TAG, "speaker ready (ES8311, NS4150B)");
    return ESP_OK;
}

// One note: a sine at `freq` (0: silence) for `ms`, with ramps and the gap at its end. False when aborted.
static bool play_note(uint16_t freq, uint32_t ms)
{
    static int16_t buf[FRAMES * 2];
    const uint32_t total = (uint32_t)SAMPLE_RATE * ms / 1000;
    const uint32_t gap = (uint32_t)SAMPLE_RATE * GAP_MS / 1000;
    const uint32_t tone = total > 2 * gap ? total - gap : total / 2;
    const uint32_t fade = (uint32_t)SAMPLE_RATE * FADE_MS / 1000;
    const uint32_t step = (uint32_t)(((uint64_t)freq << 32) / SAMPLE_RATE);
    uint32_t phase = 0;

    for (uint32_t done = 0; done < total;) {
        const uint32_t n = total - done < FRAMES ? total - done : FRAMES;

        if (atomic_load(&s_abort)) {
            return false;
        }
        for (uint32_t i = 0; i < n; i++, done++) {
            int32_t v = 0;

            if (freq && done < tone) {
                v = s_sine[phase >> 24];
                phase += step;
                if (done < fade) {
                    v = v * (int32_t)done / (int32_t)fade;
                } else if (tone - done < fade) {
                    v = v * (int32_t)(tone - done) / (int32_t)fade;
                }
            }
            buf[2 * i] = (int16_t)v;
            buf[2 * i + 1] = (int16_t)v;
        }
        if (esp_codec_dev_write(s_dev, buf, (int)(n * 2 * sizeof(int16_t))) != ESP_CODEC_DEV_OK) {
            ESP_LOGW(TAG, "write failed");
            return false;
        }
    }
    return true;
}

static void sound_task(void *arg)
{
    (void)arg;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        for (;;) {
            xSemaphoreTake(s_lock, portMAX_DELAY);
            rtttl_note_t *notes = s_pending;
            const size_t count = s_pending_count;
            const int volume = s_pending_volume;

            s_pending = NULL;
            atomic_store(&s_abort, false);
            xSemaphoreGive(s_lock);
            if (!notes) {
                break;
            }
            esp_codec_dev_sample_info_t fs = {.sample_rate = SAMPLE_RATE, .channel = 2, .bits_per_sample = 16};

            atomic_store(&s_playing, true);
            if (esp_codec_dev_open(s_dev, &fs) == ESP_CODEC_DEV_OK) {
                esp_codec_dev_set_out_vol(s_dev, volume);
                bool ok = true;

                for (size_t i = 0; i < count && ok; i++) {
                    ok = play_note(notes[i].freq_hz, notes[i].ms);
                }
                if (ok) {
                    play_note(0, 60); // let the last note leave the DMA before the amplifier goes off
                }
                esp_codec_dev_close(s_dev);
            } else {
                ESP_LOGW(TAG, "codec open failed");
            }
            free(notes);
            atomic_store(&s_playing, false);
        }
    }
}

bool sound_available(void)
{
    return true;
}

esp_err_t sound_play(const char *rtttl, int volume)
{
    size_t count;
    rtttl_note_t *notes = malloc(RTTTL_MAX_NOTES * sizeof(*notes));

    if (!notes) {
        return ESP_ERR_NO_MEM;
    }
    esp_err_t err = rtttl_parse(rtttl, notes, RTTTL_MAX_NOTES, &count, NULL);

    if (err != ESP_OK) {
        free(notes);
        return err;
    }
    if (volume < 0) {
        volume = 0;
    } else if (volume > 100) {
        volume = 100;
    }
    if (!s_lock) {
        s_lock = xSemaphoreCreateMutex();
        if (!s_lock) {
            free(notes);
            return ESP_ERR_NO_MEM;
        }
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (!s_dev && hw_init() != ESP_OK) {
        xSemaphoreGive(s_lock);
        free(notes);
        return ESP_FAIL;
    }
    if (!s_task && xTaskCreate(sound_task, "sound", 4096, NULL, 3, &s_task) != pdPASS) {
        s_task = NULL;
        xSemaphoreGive(s_lock);
        free(notes);
        return ESP_ERR_NO_MEM;
    }
    free(s_pending); // a melody queued but not started yet
    s_pending = notes;
    s_pending_count = count;
    s_pending_volume = volume;
    atomic_store(&s_abort, true); // ends the melody that plays, if any
    xSemaphoreGive(s_lock);
    xTaskNotifyGive(s_task);
    return ESP_OK;
}

void sound_stop(void)
{
    if (!s_lock) {
        return;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    free(s_pending);
    s_pending = NULL;
    atomic_store(&s_abort, true);
    xSemaphoreGive(s_lock);
}

bool sound_playing(void)
{
    return atomic_load(&s_playing);
}

#else // no speaker on this board

bool sound_available(void)
{
    return false;
}

esp_err_t sound_play(const char *rtttl, int volume)
{
    (void)rtttl;
    (void)volume;
    ESP_LOGD(TAG, "no speaker on this board");
    return ESP_ERR_NOT_SUPPORTED;
}

void sound_stop(void)
{
}

bool sound_playing(void)
{
    return false;
}

#endif
