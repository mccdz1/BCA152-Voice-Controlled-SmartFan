#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

bool shadow_delta(const char *json, size_t length, uint32_t *last_version, int *level);
int shadow_report(char *out, size_t capacity, int level, bool sync_desired);
