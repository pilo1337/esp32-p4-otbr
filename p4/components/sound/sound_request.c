// POST /device/sound body, see sound.h. Pure.
#include <string.h>

#include "cJSON.h"
#include "sound.h"

esp_err_t sound_request_parse(const char *body, sound_request_t *req, const char **detail)
{
    cJSON *root = body ? cJSON_Parse(body) : NULL;
    esp_err_t err = ESP_ERR_INVALID_ARG;
    bool have_rtttl = false;

    *detail = "body";
    req->rtttl[0] = '\0';
    req->volume = SOUND_VOLUME_DEFAULT;
    if (!cJSON_IsObject(root)) {
        goto out;
    }
    for (const cJSON *item = root->child; item; item = item->next) {
        if (strcmp(item->string, "rtttl") == 0 && !have_rtttl) {
            *detail = "rtttl";
            if (!cJSON_IsString(item)) {
                goto out;
            }
            if (strlen(item->valuestring) > RTTTL_MAX_LEN) {
                err = ESP_ERR_INVALID_SIZE;
                goto out;
            }
            strcpy(req->rtttl, item->valuestring);
            have_rtttl = true;
        } else if (strcmp(item->string, "volume") == 0) {
            *detail = "volume";
            if (!cJSON_IsNumber(item) || item->valuedouble != (double)(int)item->valuedouble || item->valueint < 0 ||
                    item->valueint > 100) {
                goto out;
            }
            req->volume = item->valueint;
        } else {
            *detail = have_rtttl && strcmp(item->string, "rtttl") == 0 ? "rtttl" : "unknown key";
            goto out;
        }
    }
    *detail = "rtttl";
    if (!have_rtttl) {
        goto out;
    }
    static rtttl_note_t notes[RTTTL_MAX_NOTES]; // only the check: the player parses again
    size_t count;

    err = rtttl_parse(req->rtttl, notes, RTTTL_MAX_NOTES, &count, NULL);
out:
    cJSON_Delete(root);
    if (err == ESP_OK) {
        *detail = NULL;
    }
    return err;
}
