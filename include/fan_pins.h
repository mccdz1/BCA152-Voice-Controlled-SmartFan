#pragma once
#include <stdint.h>

namespace pins {
#if defined(FAN_WROOM) && defined(CONFIG_IDF_TARGET_ESP32)
constexpr char profile[] = "WROOM | buffered";
constexpr uint8_t buttons[] = {32, 33, 25, 26};
#elif defined(FAN_S3) && defined(CONFIG_IDF_TARGET_ESP32S3)
constexpr char profile[] = "S3 | buffered";
constexpr uint8_t buttons[] = {4, 5, 6, 7};
#elif defined(FAN_LEGACY_S3) && defined(CONFIG_IDF_TARGET_ESP32S3)
constexpr char profile[] = "S3 | original active-low";
constexpr uint8_t buttons[] = {4, 5, 6, 7};
#else
#error "Select the matching PlatformIO board profile"
#endif

// Buttons: Stop, Low, Normal, High. Outputs: Low, Normal, High.
#ifdef FAN_LEGACY_S3
constexpr uint8_t outputs[] = {16, 17, 18};
constexpr uint8_t active = 0;
constexpr uint8_t enable = 15;
#else
constexpr uint8_t outputs[] = {16, 17, 21};
constexpr uint8_t active = 1;
#endif
constexpr uint8_t idle = 1 - active;
}
