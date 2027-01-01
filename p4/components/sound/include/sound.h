// The board's speaker: RTTTL melodies through the ES8311 codec and the NS4150B amplifier (ESP32-P4-NANO only).
// API: GET/POST/DELETE /device/sound (docs/api.md, "Sound").
#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "esp_err.h"
#include "rtttl.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SOUND_VOLUME_DEFAULT 60
#define SOUND_BODY_MAX (RTTTL_MAX_LEN + 128) // POST /device/sound

typedef struct {
    char rtttl[RTTTL_MAX_LEN + 1];
    int volume; // 0..100
} sound_request_t;

/* Pure. Parses the POST body {"rtttl": "<melody>", "volume": 0..100} ("volume" optional, SOUND_VOLUME_DEFAULT) and
 * checks the melody. ESP_OK; ESP_ERR_INVALID_ARG with `*detail` the offending field ("body", "rtttl", "volume", or an
 * unknown key's "unknown key"); ESP_ERR_INVALID_SIZE for a melody over RTTTL_MAX_LEN characters or RTTTL_MAX_NOTES
 * notes. */
esp_err_t sound_request_parse(const char *body, sound_request_t *req, const char **detail);

/* Starts the codec, the player and the microphone's level meter (at boot). ESP_ERR_NOT_SUPPORTED on a board
 * without the speaker. */
esp_err_t sound_start(void);

/* Whether the speaker works: this board has it and sound_start() succeeded. */
bool sound_available(void);

typedef struct {
    float level_dbfs;     // the last second's RMS
    float max_10s_dbfs;   // the loudest second of the last ten
    float level_dbfs_a;   // the same, A-weighted (aweight.h)
    float max_10s_dbfs_a;
} sound_mic_level_t;

/* The microphone's level in dBFS, plain and A-weighted. False without the microphone. */
bool sound_mic_level(sound_mic_level_t *out);

/* Starts playing `rtttl` at `volume` (0..100), replacing a melody that plays. Returns at once. ESP_ERR_NOT_SUPPORTED
 * without the speaker, ESP_ERR_INVALID_ARG/ESP_ERR_INVALID_SIZE as rtttl_parse, ESP_ERR_NO_MEM, ESP_FAIL when the
 * audio hardware did not start. */
esp_err_t sound_play(const char *rtttl, int volume);

/* Stops a melody that plays; nothing when none does. */
void sound_stop(void);

bool sound_playing(void);

#ifdef __cplusplus
}
#endif
