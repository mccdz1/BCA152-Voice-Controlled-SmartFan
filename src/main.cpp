#include <Arduino.h>
#include <WiFi.h>
#include <SinricPro.h>
#include <SinricProFan.h>
#include "fan_config.h"
#include "fan_control.h"
#include "fan_pins.h"

namespace {
fan::Controller control;
fan::Buttons keys;
bool started = false;
bool connected = false;
bool sendPower = false;
bool sendLevel = false;
uint32_t lastSend = 0;
uint32_t lastReconnect = 0;

void logLine(const char *line) {
  Serial.println(line);
#if ARDUINO_USB_CDC_ON_BOOT
  Serial0.println(line);
#endif
}

void printState() {
  char line[126];
  snprintf(line, sizeof line, "[%s] target %d%% | output %s %d%% | channel %d | %s",
           pins::profile, control.target(), fan::name(control.applied()), control.applied(),
           fan::channel(control.applied()), connected ? "cloud connected" : "local");
  logLine(line);
}

void allOff() {
  for (auto pin : pins::outputs) digitalWrite(pin, pins::idle);
}

void applyOutputs() {
  if (!control.tick(millis())) return;
  allOff();
  const int selected = fan::channel(control.applied());
  if (selected) digitalWrite(pins::outputs[selected - 1], pins::active);
  printState();
}

void checkButtons() {
  uint8_t pressed = 0;
  for (unsigned i = 0; i < 4; ++i)
    if (digitalRead(pins::buttons[i]) == LOW) pressed |= 1U << i;
  const int speed = keys.poll(pressed, millis());
  if (speed != fan::noPress) {
    control.request(speed);
    sendPower = sendLevel = true;
  }
  applyOutputs();
}

bool onPower(const String &, bool &on) {
  if (on && keys.blocked()) return false;
  control.power(on);
  sendLevel = true;
  return true;
}

bool onLevel(const String &, int &level) {
  if (level > 0 && keys.blocked()) return false;
  control.request(level);
  level = control.target();
  sendPower = true;
  return true;
}

bool onAdjust(const String &, int &delta) {
  if (keys.blocked()) return false;
  control.adjust(delta);
  delta = control.target();
  sendPower = true;
  return true;
}

void startCloud() {
  SinricProFan &device = SinricPro[FAN_DEVICE_ID];
  device.onPowerState(onPower);
  device.onPowerLevel(onLevel);
  device.onAdjustPowerLevel(onAdjust);
  SinricPro.onConnected([]() {
    connected = true;
    sendLevel = sendPower = true;
    logLine("[Cloud] Sinric Pro connected");
  });
  SinricPro.onDisconnected([]() {
    connected = false;
    logLine("[Cloud] Offline. Buttons remain available.");
  });
  SinricPro.restoreDeviceStates(false);
  SinricPro.begin(APP_KEY, APP_SECRET);
  started = true;
}

void serviceCloud() {
  if (WiFi.status() != WL_CONNECTED) {
    connected = false;
    if (uint32_t(millis() - lastReconnect) >= 30000) {
      lastReconnect = millis();
      WiFi.reconnect();
    }
    return;
  }
  if (!started) startCloud();
  SinricPro.handle();
  // Publish only the actual settled state, never the off interval between speeds.
  if (!connected || control.applied() != control.target() || !SinricPro.getTimestamp()
      || (!sendPower && !sendLevel) || uint32_t(millis() - lastSend) < 1500) return;
  SinricProFan &device = SinricPro[FAN_DEVICE_ID];
  lastSend = millis();
  if (sendPower) {
    if (device.sendPowerStateEvent(control.applied() != 0)) sendPower = false;
  } else if (device.sendPowerLevelEvent(control.applied())) {
    sendLevel = false;
  }
}
}  // namespace

void setup() {
#ifdef FAN_LEGACY_S3
  digitalWrite(pins::enable, LOW);
  pinMode(pins::enable, OUTPUT);
#endif
  allOff();
  for (auto pin : pins::outputs) pinMode(pin, OUTPUT);
  allOff();
#ifdef FAN_LEGACY_S3
  digitalWrite(pins::enable, HIGH);
#endif
  for (auto pin : pins::buttons) pinMode(pin, INPUT_PULLUP);
  Serial.begin(115200);
#if ARDUINO_USB_CDC_ON_BOOT
  Serial0.begin(115200);
#endif
  printState();
  if (cloudConfigured()) {
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(WIFI_SSID, WIFI_PASS);
    lastReconnect = millis();
  } else {
    logLine("[Local] Buttons enabled. Configure include/secrets.h for Sinric Pro.");
  }
}

void loop() {
  checkButtons();
  if (cloudConfigured()) serviceCloud();
  static uint32_t lastStatus = 0;
  if (uint32_t(millis() - lastStatus) >= 5000) {
    lastStatus = millis();
    printState();
  }
  delay(2);
}
