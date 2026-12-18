#pragma once
#if __has_include("secrets.h")
#include "secrets.h"
#else
#include "secrets.example.h"
#endif

inline bool cloudConfigured() {
  return WIFI_SSID[0] && WIFI_PASS[0] && APP_KEY[0] && APP_SECRET[0] && FAN_DEVICE_ID[0];
}
