// The speaker of the ESP32-P4-NANO, see sound.h. Pins from the NANO schematic (Waveshare, 2024-10-25): ES8311 on I2C
// GPIO 7 (SDA) / 8 (SCL), address 0x18 (CE pulled low); I2S MCLK 13, SCLK 12, LRCK 10, DSDIN (the P4's data out) 9,
// ASDOUT 11 (the codec's ADC: the on-board microphone MIC1); NS4150B enable PA_CTRL on GPIO 53 (R74 10 k pull-down:
// off until driven). The codec runs from boot in both directions: the microphone feeds a level meter (only the level
// is kept, no audio leaves the board), and the amplifier is switched on only while a melody plays.
#include <math.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "aweight.h"
#include "sound.h"

#if OTBR_SOUND_ES8311
#include "driver/gpio.h"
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
#define PIN_I2S_DIN 11
#define PIN_PA_CTRL 53

#define SAMPLE_RATE 16000
#define FRAMES 256      // stereo frames per write
#define FADE_MS 4       // ramp at each note's start and end, against clicks
#define GAP_MS 15       // silence at each note's end, so repeated notes stay apart
#define AMPLITUDE 32000 // of 32767: the NANO's small speaker needs the full swing
#define DRIVE 1.6f      // the sine is driven into soft clipping: louder on a small speaker, still round

static SemaphoreHandle_t s_lock;
static TaskHandle_t s_task;
static esp_codec_dev_handle_t s_dev;    // speaker
static esp_codec_dev_handle_t s_mic;    // microphone
static esp_err_t s_init_err = ESP_ERR_INVALID_STATE; // of sound_start()
#define MIC_GAIN_DB 24.0f
#define MIC_BLOCK 1600 // stereo frames: 100 ms
static float s_level_db[10]; // the RMS of each of the last ten seconds, dBFS
static float s_level_a_db[10]; // the same, A-weighted
static atomic_int s_level_centi = -12000; // last second's RMS, hundredths of a dBFS
static atomic_int s_max10_centi = -12000; // the loudest second of the last ten
static atomic_int s_level_a_centi = -12000; // A-weighted
static atomic_int s_max10_a_centi = -12000;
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
    i2s_chan_handle_t tx, rx;
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);

    chan_cfg.auto_clear = true;
    err = i2s_new_channel(&chan_cfg, &tx, &rx);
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
            .din = PIN_I2S_DIN,
        },
    };
    err = i2s_channel_init_std_mode(tx, &std_cfg);
    if (err == ESP_OK) {
        err = i2s_channel_init_std_mode(rx, &std_cfg);
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "I2S std mode: %s", esp_err_to_name(err));
        return err;
    }
    audio_codec_i2s_cfg_t i2s_cfg = {.port = I2S_NUM_0, .tx_handle = tx, .rx_handle = rx};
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
        .codec_mode = ESP_CODEC_DEV_WORK_MODE_BOTH,
        .pa_pin = -1, // switched here: the codec stays open for the microphone
        .no_dac_ref = true,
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
    dev_cfg.dev_type = ESP_CODEC_DEV_TYPE_IN;
    s_mic = esp_codec_dev_new(&dev_cfg);
    if (!s_dev || !s_mic) {
        return ESP_FAIL;
    }
    esp_codec_dev_sample_info_t fs = {.sample_rate = SAMPLE_RATE, .channel = 2, .bits_per_sample = 16};

    if (esp_codec_dev_open(s_dev, &fs) != ESP_CODEC_DEV_OK || esp_codec_dev_open(s_mic, &fs) != ESP_CODEC_DEV_OK) {
        ESP_LOGE(TAG, "codec open failed");
        return ESP_FAIL;
    }
    esp_codec_dev_set_in_gain(s_mic, MIC_GAIN_DB);
    const gpio_config_t pa = {.pin_bit_mask = 1ULL << PIN_PA_CTRL, .mode = GPIO_MODE_OUTPUT};

    gpio_config(&pa);
    gpio_set_level(PIN_PA_CTRL, 0);
    for (int i = 0; i < 256; i++) {
        s_sine[i] = (int16_t)(AMPLITUDE * tanhf(DRIVE * sinf(2.0f * (float)M_PI * (float)i / 256.0f)) / tanhf(DRIVE));
    }
    ESP_LOGI(TAG, "speaker and microphone ready (ES8311, NS4150B)");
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
            atomic_store(&s_playing, true);
            esp_codec_dev_set_out_vol(s_dev, volume);
            gpio_set_level(PIN_PA_CTRL, 1);
            play_note(0, 20); // the amplifier settles
            bool ok = true;

            for (size_t i = 0; i < count && ok; i++) {
                ok = play_note(notes[i].freq_hz, notes[i].ms);
            }
            play_note(0, 60); // let the last note leave the DMA before the amplifier goes off
            gpio_set_level(PIN_PA_CTRL, 0);
            free(notes);
            atomic_store(&s_playing, false);
        }
    }
}

// The microphone's level: 100 ms blocks of the left channel (the ADC), one RMS per second, the last ten kept.
static float to_db(double sum, uint32_t n)
{
    const double rms = sqrt(sum / n) / 32768.0;

    return rms > 1e-6 ? (float)(20.0 * log10(rms)) : -120.0f;
}

static float ring_max(const float *ring)
{
    float max = -120.0f;

    for (int i = 0; i < 10; i++) {
        if (ring[i] > max) {
            max = ring[i];
        }
    }
    return max;
}

static void mic_task(void *arg)
{
    (void)arg;
    static int16_t buf[MIC_BLOCK * 2];
    aweight_t aw;
    double sum = 0, sum_a = 0;
    uint32_t n = 0;
    int idx = 0;

    aweight_reset(&aw);
    for (;;) {
        if (esp_codec_dev_read(s_mic, buf, sizeof(buf)) != ESP_CODEC_DEV_OK) {
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }
        for (int i = 0; i < MIC_BLOCK; i++) {
            const float v = buf[2 * i];
            const float a = aweight_step(&aw, v);

            sum += (double)v * v;
            sum_a += (double)a * a;
        }
        n += MIC_BLOCK;
        if (n < SAMPLE_RATE) {
            continue;
        }
        s_level_db[idx] = to_db(sum, n);
        s_level_a_db[idx] = to_db(sum_a, n);
        atomic_store(&s_level_centi, (int)lroundf(s_level_db[idx] * 100));
        atomic_store(&s_level_a_centi, (int)lroundf(s_level_a_db[idx] * 100));
        atomic_store(&s_max10_centi, (int)lroundf(ring_max(s_level_db) * 100));
        atomic_store(&s_max10_a_centi, (int)lroundf(ring_max(s_level_a_db) * 100));
        sum = 0;
        sum_a = 0;
        n = 0;
        idx = (idx + 1) % 10;
    }
}

esp_err_t sound_start(void)
{
    for (int i = 0; i < 10; i++) {
        s_level_db[i] = -120.0f;
        s_level_a_db[i] = -120.0f;
    }
    s_lock = xSemaphoreCreateMutex();
    if (!s_lock) {
        return s_init_err = ESP_ERR_NO_MEM;
    }
    s_init_err = hw_init();
    if (s_init_err != ESP_OK) {
        return s_init_err;
    }
    if (xTaskCreate(sound_task, "sound", 4096, NULL, 3, &s_task) != pdPASS ||
            xTaskCreate(mic_task, "mic", 4096, NULL, 2, NULL) != pdPASS) {
        return s_init_err = ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

bool sound_available(void)
{
    return s_init_err == ESP_OK;
}

bool sound_mic_level(sound_mic_level_t *out)
{
    if (s_init_err != ESP_OK) {
        return false;
    }
    out->level_dbfs = atomic_load(&s_level_centi) / 100.0f;
    out->max_10s_dbfs = atomic_load(&s_max10_centi) / 100.0f;
    out->level_dbfs_a = atomic_load(&s_level_a_centi) / 100.0f;
    out->max_10s_dbfs_a = atomic_load(&s_max10_a_centi) / 100.0f;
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
    if (s_init_err != ESP_OK) {
        free(notes);
        return s_init_err == ESP_ERR_INVALID_STATE ? ESP_ERR_NOT_SUPPORTED : ESP_FAIL;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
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
    if (s_init_err != ESP_OK) {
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

esp_err_t sound_start(void)
{
    return ESP_ERR_NOT_SUPPORTED;
}

bool sound_mic_level(sound_mic_level_t *out)
{
    (void)out;
    return false;
}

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
