#include "shadow.h"
#include "fan.h"
#include "cJSON.h"
#include <stdio.h>
#include <string.h>

bool shadow_delta(const char *json, size_t length, uint32_t *last_version, int *level)
{
    if (!json || !length || length > 2048 || memchr(json, 0, length)) return false;
    const char *end = NULL;
    cJSON *root = cJSON_ParseWithLengthOpts(json, length, &end, false);
    if (!root) return false;
    while (end < json + length && strchr(" \t\r\n", *end)) ++end;

    const cJSON *v = cJSON_GetObjectItemCaseSensitive(root, "version");
    const cJSON *state = cJSON_GetObjectItemCaseSensitive(root, "state");
    const cJSON *value = cJSON_GetObjectItemCaseSensitive(state, "powerlevel");
    bool ok = end == json + length && cJSON_IsObject(root) && cJSON_IsObject(state)
        && cJSON_IsNumber(v) && v->valuedouble > *last_version && v->valuedouble <= UINT32_MAX
        && (uint32_t)v->valuedouble == v->valuedouble
        && cJSON_IsNumber(value) && value->valuedouble == value->valueint
        && value->valueint >= 0 && value->valueint <= 100;
    if (ok) {
        *last_version = (uint32_t)v->valuedouble;
        *level = value->valueint;
    }
    cJSON_Delete(root);
    return ok;
}

int shadow_report(char *out, size_t capacity, int level, bool sync_desired)
{
    if (level != fan_level(level)) return -1;
    int size = sync_desired
        ? snprintf(out, capacity,
            "{\"state\":{\"desired\":{\"powerlevel\":%d},\"reported\":{\"powerlevel\":%d}}}",
            level, level)
        : snprintf(out, capacity, "{\"state\":{\"reported\":{\"powerlevel\":%d}}}", level);
    return size > 0 && (size_t)size < capacity ? size : -1;
}
