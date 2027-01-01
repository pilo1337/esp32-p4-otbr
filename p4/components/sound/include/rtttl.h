// RTTTL ("Ring Tone Text Transfer Language") melodies: "name:d=4,o=5,b=63:8e6,8d#6,p,16c.7". Pure: the parser has no
// hardware or RTOS dependency, so the host tests cover it.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define RTTTL_MAX_LEN 1024  // characters of a melody string, the name included
#define RTTTL_MAX_NOTES 256 // notes and pauses of one melody

typedef struct {
    uint16_t freq_hz; // 0 for a pause
    uint16_t ms;      // the note's full length; the player leaves a short gap at its end
} rtttl_note_t;

/* Parses `s` into at most `cap` notes. ESP_OK with `*count` notes (at least one); ESP_ERR_INVALID_ARG for a malformed
 * melody (`*err_at` the offset of the offending character, when not NULL); ESP_ERR_INVALID_SIZE for more than `cap`
 * notes or a string over RTTTL_MAX_LEN. Defaults without a "d=", "o=" or "b=" entry: 4, 6, 63 (the format's own).
 * Accepted: durations 1, 2, 4, 8, 16, 32; octaves 3 to 8; tempo 25 to 900 beats per minute; '#' and '.' in either
 * order after the note letter; spaces around the separators. */
esp_err_t rtttl_parse(const char *s, rtttl_note_t *out, size_t cap, size_t *count, size_t *err_at);

#ifdef __cplusplus
}
#endif
