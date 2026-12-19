#pragma once

#include <stdbool.h>
#include <stdint.h>

// Keep the group's original ESP32-S3 breadboard layout.
enum {
    FAN_BTN_STOP = 4, FAN_BTN_LOW = 5, FAN_BTN_NORMAL = 6, FAN_BTN_HIGH = 7,
    FAN_OE = 15, FAN_RELAY_LOW = 16, FAN_RELAY_NORMAL = 17, FAN_RELAY_HIGH = 18,
    FAN_GAP_MS = 250, FAN_DEBOUNCE_MS = 30
};

static inline int fan_level(int percent)
{
    if (percent <= 0) return 0;
    if (percent <= 33) return 33;
    if (percent <= 66) return 66;
    return 100;
}

// Each bit represents one energized relay, starting with K1.
static inline unsigned fan_relay_mask(int level)
{
    switch (level) {
    case 33: return 1u;
    case 66: return 2u;
    case 100: return 4u;
    default: return 0u;
    }
}

typedef struct {
    unsigned sample;
    uint32_t changed;
    bool held;
} fan_buttons_t;

// Pressed bits are Stop, Low, Normal and High, starting at the least significant bit.
static inline int fan_button(fan_buttons_t *b, unsigned mask, uint32_t now)
{
    if (mask != b->sample) {
        b->sample = mask;
        b->changed = now;
    }
    if (mask & 1u) {
        b->held = true;
        return 0;
    }
    if (mask & (mask - 1u)) {
        b->held = true; // Ignore simultaneous speeds until the buttons are released.
        return -1;
    }
    if (now - b->changed < FAN_DEBOUNCE_MS) return -1;
    if (!mask) b->held = false;
    if (!mask || b->held) return -1;
    b->held = true;
    return mask == 2 ? 33 : mask == 4 ? 66 : 100;
}

typedef struct {
    int target;
    uint32_t changed;
    bool waiting;
} fan_drive_t;

static inline void fan_request(fan_drive_t *drive, int percent, uint32_t now)
{
    const int next = fan_level(percent);
    if (next == drive->target) return;
    drive->target = next;
    drive->changed = now;
    drive->waiting = next != 0;
}

// Poll after each request and on every pass so Stop can cancel a pending speed.
static inline int fan_output(fan_drive_t *drive, uint32_t now)
{
    if (drive->waiting && now - drive->changed < FAN_GAP_MS) return 0;
    drive->waiting = false;
    return drive->target;
}
