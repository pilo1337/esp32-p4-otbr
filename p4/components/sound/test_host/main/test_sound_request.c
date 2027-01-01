// POST /device/sound body (sound_request.c).
#include <stdlib.h>
#include <string.h>

#include "sound.h"
#include "unity.h"

static sound_request_t req;

TEST_CASE("On a melody and a volume: both are taken", "[sound]")
{
    const char *detail = "x";

    TEST_ASSERT_EQUAL(ESP_OK, sound_request_parse("{\"rtttl\":\"t:d=4:a,b\",\"volume\":30}", &req, &detail));
    TEST_ASSERT_EQUAL_STRING("t:d=4:a,b", req.rtttl);
    TEST_ASSERT_EQUAL(30, req.volume);
    TEST_ASSERT_NULL(detail);
}

TEST_CASE("Without a volume: the default", "[sound]")
{
    const char *detail;

    TEST_ASSERT_EQUAL(ESP_OK, sound_request_parse("{\"rtttl\":\"t::c\"}", &req, &detail));
    TEST_ASSERT_EQUAL(SOUND_VOLUME_DEFAULT, req.volume);
}

TEST_CASE("On bad bodies: INVALID_ARG naming the field", "[sound]")
{
    static const struct {
        const char *body;
        const char *detail;
    } bad[] = {
        {"not json", "body"},
        {"[1]", "body"},
        {"{}", "rtttl"},
        {"{\"volume\":10}", "rtttl"},
        {"{\"rtttl\":5}", "rtttl"},
        {"{\"rtttl\":\"t:d=3:a\"}", "rtttl"},
        {"{\"rtttl\":\"t::a\",\"volume\":101}", "volume"},
        {"{\"rtttl\":\"t::a\",\"volume\":-1}", "volume"},
        {"{\"rtttl\":\"t::a\",\"volume\":2.5}", "volume"},
        {"{\"rtttl\":\"t::a\",\"volume\":\"5\"}", "volume"},
        {"{\"rtttl\":\"t::a\",\"loud\":true}", "unknown key"},
        {"{\"rtttl\":\"t::a\",\"rtttl\":\"t::b\"}", "rtttl"},
    };

    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        const char *detail = NULL;

        TEST_ASSERT_EQUAL_MESSAGE(ESP_ERR_INVALID_ARG, sound_request_parse(bad[i].body, &req, &detail), bad[i].body);
        TEST_ASSERT_EQUAL_STRING_MESSAGE(bad[i].detail, detail, bad[i].body);
    }
    const char *detail;

    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, sound_request_parse(NULL, &req, &detail));
}

TEST_CASE("On a melody over the limit: INVALID_SIZE", "[sound]")
{
    const size_t n = RTTTL_MAX_LEN + 1;
    char *body = malloc(n + 32);
    const char *detail;

    strcpy(body, "{\"rtttl\":\"t::");
    size_t len = strlen(body);

    memset(body + len, 'a', n);
    strcpy(body + len + n, "\"}");
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_SIZE, sound_request_parse(body, &req, &detail));
    free(body);
}

void app_main(void)
{
    UNITY_BEGIN();
    unity_run_all_tests();
    int failures = (int)UNITY_END();

    exit(failures == 0 ? 0 : 1);
}
