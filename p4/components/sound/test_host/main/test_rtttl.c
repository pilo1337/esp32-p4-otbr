// RTTTL parser (rtttl.c).
#include <stdlib.h>
#include <string.h>

#include "rtttl.h"
#include "unity.h"

static rtttl_note_t notes[RTTTL_MAX_NOTES];

TEST_CASE("On a melody with defaults: notes get the default duration, octave and tempo", "[rtttl]")
{
    size_t n;

    TEST_ASSERT_EQUAL(ESP_OK, rtttl_parse("t:d=4,o=5,b=120:a,p,8c6", notes, RTTTL_MAX_NOTES, &n, NULL));
    TEST_ASSERT_EQUAL(3, n);
    TEST_ASSERT_EQUAL_UINT16(880, notes[0].freq_hz); // a5
    TEST_ASSERT_EQUAL_UINT16(500, notes[0].ms);      // a quarter at 120 bpm
    TEST_ASSERT_EQUAL_UINT16(0, notes[1].freq_hz);   // pause
    TEST_ASSERT_EQUAL_UINT16(500, notes[1].ms);
    TEST_ASSERT_EQUAL_UINT16(1047, notes[2].freq_hz); // c6
    TEST_ASSERT_EQUAL_UINT16(250, notes[2].ms);
}

TEST_CASE("Without a defaults entry: the format's own defaults d=4, o=6, b=63", "[rtttl]")
{
    size_t n;

    TEST_ASSERT_EQUAL(ESP_OK, rtttl_parse("x::a", notes, RTTTL_MAX_NOTES, &n, NULL));
    TEST_ASSERT_EQUAL(1, n);
    TEST_ASSERT_EQUAL_UINT16(1760, notes[0].freq_hz);
    TEST_ASSERT_EQUAL_UINT16(952, notes[0].ms); // 60000 / 63
}

TEST_CASE("On sharps, dots on either side of the octave and octave 4: the right pitch and length", "[rtttl]")
{
    size_t n;

    TEST_ASSERT_EQUAL(ESP_OK, rtttl_parse("t:d=8,o=5,b=60:c#4,4a.4,4a4.", notes, RTTTL_MAX_NOTES, &n, NULL));
    TEST_ASSERT_EQUAL(3, n);
    TEST_ASSERT_EQUAL_UINT16(277, notes[0].freq_hz);
    TEST_ASSERT_EQUAL_UINT16(500, notes[0].ms);
    TEST_ASSERT_EQUAL_UINT16(440, notes[1].freq_hz);
    TEST_ASSERT_EQUAL_UINT16(1500, notes[1].ms);
    TEST_ASSERT_EQUAL_UINT16(440, notes[2].freq_hz);
    TEST_ASSERT_EQUAL_UINT16(1500, notes[2].ms);
}

TEST_CASE("On b#: the next octave's c", "[rtttl]")
{
    size_t n;

    TEST_ASSERT_EQUAL(ESP_OK, rtttl_parse("t:o=5:b#", notes, RTTTL_MAX_NOTES, &n, NULL));
    TEST_ASSERT_EQUAL_UINT16(1047, notes[0].freq_hz);
}

TEST_CASE("On spaces, upper case and a trailing comma: accepted", "[rtttl]")
{
    size_t n;

    TEST_ASSERT_EQUAL(ESP_OK, rtttl_parse("Nokia: D=4, O=5, B=125 : 8E6, 8D6, 4F#5,", notes, RTTTL_MAX_NOTES, &n, NULL));
    TEST_ASSERT_EQUAL(3, n);
    TEST_ASSERT_EQUAL_UINT16(1319, notes[0].freq_hz);
    TEST_ASSERT_EQUAL_UINT16(740, notes[2].freq_hz);
}

TEST_CASE("On malformed melodies: INVALID_ARG with the offending offset", "[rtttl]")
{
    size_t n, at;
    static const struct {
        const char *s;
        size_t at;
    } bad[] = {
        {"no colon", 8},
        {"t:d=3:a", 4},        // duration 3
        {"t:o=9:a", 4},        // octave 9
        {"t:b=10:a", 4},       // tempo too slow
        {"t:x=4:a", 2},        // unknown key
        {"t:d=4:h", 6},        // note letter
        {"t:d=4:p#", 7},       // sharp pause
        {"t:d=4:a.5.", 9},     // two dots
        {"t:d=4:3a", 6},       // duration 3 on a note
        {"t:d=4:a9", 7},       // octave 9 on a note
        {"t:d=4:a b", 8},      // missing comma
        {"t:d=4:", 6},         // no note
    };

    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        at = 999;
        TEST_ASSERT_EQUAL_MESSAGE(ESP_ERR_INVALID_ARG, rtttl_parse(bad[i].s, notes, RTTTL_MAX_NOTES, &n, &at), bad[i].s);
        TEST_ASSERT_EQUAL_MESSAGE(bad[i].at, at, bad[i].s);
        TEST_ASSERT_EQUAL(0, n);
    }
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, rtttl_parse(NULL, notes, RTTTL_MAX_NOTES, &n, NULL));
}

TEST_CASE("On more notes than fit or a string over the limit: INVALID_SIZE", "[rtttl]")
{
    size_t n;

    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_SIZE, rtttl_parse("t::a,b,c", notes, 2, &n, NULL));
    char *long_s = malloc(RTTTL_MAX_LEN + 2);

    memset(long_s, 'a', RTTTL_MAX_LEN + 1);
    long_s[0] = 't';
    long_s[1] = ':';
    long_s[2] = ':';
    long_s[RTTTL_MAX_LEN + 1] = '\0';
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_SIZE, rtttl_parse(long_s, notes, RTTTL_MAX_NOTES, &n, NULL));
    free(long_s);
}
