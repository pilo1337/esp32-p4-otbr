// RTTTL parser, see rtttl.h. Pure.
#include <ctype.h>
#include <stdbool.h>
#include <string.h>

#include "rtttl.h"

// Octave 4, C..B, in hundredths of a hertz (A4 = 440 Hz, equal temperament).
static const uint32_t k_octave4_centi_hz[12] = {
    26163, 27718, 29366, 31113, 32963, 34923, 36999, 39200, 41530, 44000, 46616, 49388,
};

typedef struct {
    const char *s;
    size_t pos;
} cursor_t;

static void skip_spaces(cursor_t *c)
{
    while (c->s[c->pos] == ' ' || c->s[c->pos] == '\t' || c->s[c->pos] == '\r' || c->s[c->pos] == '\n') {
        c->pos++;
    }
}

// A decimal number of at most 4 digits; false without a digit.
static bool read_number(cursor_t *c, unsigned *value)
{
    unsigned v = 0;
    size_t digits = 0;

    while (isdigit((unsigned char)c->s[c->pos])) {
        if (++digits > 4) {
            return false;
        }
        v = v * 10 + (unsigned)(c->s[c->pos++] - '0');
    }
    *value = v;
    return digits > 0;
}

static bool valid_duration(unsigned d)
{
    return d == 1 || d == 2 || d == 4 || d == 8 || d == 16 || d == 32;
}

static bool valid_octave(unsigned o)
{
    return o >= 3 && o <= 8;
}

static uint16_t note_freq(int semitone, unsigned octave)
{
    uint32_t centi = k_octave4_centi_hz[semitone];

    if (octave >= 4) {
        centi <<= (octave - 4);
    } else {
        centi >>= (4 - octave);
    }
    return (uint16_t)((centi + 50) / 100);
}

static esp_err_t fail(const cursor_t *c, size_t *err_at)
{
    if (err_at) {
        *err_at = c->pos;
    }
    return ESP_ERR_INVALID_ARG;
}

esp_err_t rtttl_parse(const char *s, rtttl_note_t *out, size_t cap, size_t *count, size_t *err_at)
{
    static const int k_letter_semitone[7] = {9, 11, 0, 2, 4, 5, 7}; // a b c d e f g
    cursor_t c = {.s = s, .pos = 0};
    unsigned def_dur = 4, def_oct = 6, bpm = 63;
    size_t n = 0;

    *count = 0;
    if (!s) {
        return fail(&c, err_at);
    }
    if (strlen(s) > RTTTL_MAX_LEN) {
        return ESP_ERR_INVALID_SIZE;
    }
    // Name: anything up to the first ':'.
    const char *colon = strchr(s, ':');

    if (!colon) {
        c.pos = strlen(s);
        return fail(&c, err_at);
    }
    c.pos = (size_t)(colon - s) + 1;
    // Defaults: "d=4,o=5,b=100", any order, each optional, ended by ':'.
    skip_spaces(&c);
    while (c.s[c.pos] != ':') {
        const char key = (char)tolower((unsigned char)c.s[c.pos]);
        unsigned v;

        if (key != 'd' && key != 'o' && key != 'b') {
            return fail(&c, err_at);
        }
        c.pos++;
        skip_spaces(&c);
        if (c.s[c.pos] != '=') {
            return fail(&c, err_at);
        }
        c.pos++;
        skip_spaces(&c);
        const size_t at = c.pos;

        if (!read_number(&c, &v)) {
            return fail(&c, err_at);
        }
        if ((key == 'd' && !valid_duration(v)) || (key == 'o' && !valid_octave(v)) ||
                (key == 'b' && (v < 25 || v > 900))) {
            c.pos = at;
            return fail(&c, err_at);
        }
        if (key == 'd') {
            def_dur = v;
        } else if (key == 'o') {
            def_oct = v;
        } else {
            bpm = v;
        }
        skip_spaces(&c);
        if (c.s[c.pos] == ',') {
            c.pos++;
            skip_spaces(&c);
        } else if (c.s[c.pos] != ':') {
            return fail(&c, err_at);
        }
    }
    c.pos++; // the second ':'
    // A whole note lasts four beats.
    const uint32_t whole_ms = 4u * 60000u / bpm;

    for (;;) {
        skip_spaces(&c);
        if (c.s[c.pos] == '\0') {
            break;
        }
        unsigned dur = def_dur, oct = def_oct;
        const size_t dur_at = c.pos;

        if (isdigit((unsigned char)c.s[c.pos])) {
            if (!read_number(&c, &dur) || !valid_duration(dur)) {
                c.pos = dur_at;
                return fail(&c, err_at);
            }
        }
        const char letter = (char)tolower((unsigned char)c.s[c.pos]);
        int semitone = -1; // -1: a pause

        if (letter >= 'a' && letter <= 'g') {
            semitone = k_letter_semitone[letter - 'a'];
        } else if (letter != 'p') {
            return fail(&c, err_at);
        }
        c.pos++;
        bool dotted = false;

        if (c.s[c.pos] == '#') {
            if (semitone < 0) {
                return fail(&c, err_at);
            }
            semitone++;
            c.pos++;
        }
        if (c.s[c.pos] == '.') {
            dotted = true;
            c.pos++;
        }
        if (isdigit((unsigned char)c.s[c.pos])) {
            const size_t oct_at = c.pos;

            if (!read_number(&c, &oct) || !valid_octave(oct)) {
                c.pos = oct_at;
                return fail(&c, err_at);
            }
        }
        if (c.s[c.pos] == '.') {
            if (dotted) {
                return fail(&c, err_at);
            }
            dotted = true;
            c.pos++;
        }
        skip_spaces(&c);
        if (c.s[c.pos] == ',') {
            c.pos++;
        } else if (c.s[c.pos] != '\0') {
            return fail(&c, err_at);
        }
        if (n == cap) {
            return ESP_ERR_INVALID_SIZE;
        }
        uint32_t ms = whole_ms / dur;

        if (dotted) {
            ms += ms / 2;
        }
        if (semitone == 12) { // b# is the next octave's c
            semitone = 0;
            oct = oct < 8 ? oct + 1 : oct;
        }
        out[n].freq_hz = semitone < 0 ? 0 : note_freq(semitone, oct);
        out[n].ms = (uint16_t)(ms > 65535 ? 65535 : ms);
        n++;
    }
    if (n == 0) {
        return fail(&c, err_at);
    }
    *count = n;
    return ESP_OK;
}
