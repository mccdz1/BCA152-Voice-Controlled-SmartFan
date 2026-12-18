#pragma once
#include <stdint.h>

// Pure logic shared by the microcontroller, desktop simulator and tests.
namespace fan {
constexpr uint32_t breakMs = 250;
constexpr uint32_t debounceMs = 30;
constexpr int noPress = -1;

inline int normalize(int percent) {
  return percent <= 0 ? 0 : percent <= 33 ? 33 : percent <= 66 ? 66 : 100;
}

inline int channel(int percent) {
  return percent == 33 ? 1 : percent == 66 ? 2 : percent == 100 ? 3 : 0;
}

inline const char *name(int percent) {
  static const char *const labels[] = {"STOP", "LOW", "NORMAL", "HIGH"};
  return labels[channel(percent)];
}

class Controller {
  int target_ = 0;
  int applied_ = 0;
  uint32_t offSince_ = 0;

 public:
  int target() const { return target_; }
  int applied() const { return applied_; }

  void request(int percent) { target_ = normalize(percent); }
  void power(bool on) {
    if (!on) request(0);
    else if (target_ == 0) request(33);
  }
  void adjust(int delta) {
    // Small down/up commands must move at least one step when possible.
    const int bounded = delta < -100 ? -100 : delta > 100 ? 100 : delta;
    const int next = normalize(target_ + bounded);
    if (bounded < 0 && next == target_) {
      request(target_ == 100 ? 66 : target_ == 66 ? 33 : 0);
    } else {
      request(next);
    }
  }

  // Returns true only when the hardware output needs to change.
  bool tick(uint32_t now) {
    if (applied_ == target_) return false;
    if (applied_ != 0) {
      applied_ = 0;
      offSince_ = now;
      return true;
    }
    if (uint32_t(now - offSince_) < breakMs) return false;
    applied_ = target_;
    return true;
  }
};

class Buttons {
  uint8_t last_ = 0;
  uint8_t stable_ = 0;
  uint32_t changed_ = 0;
  bool blocked_ = false;
 public:
  bool blocked() const { return blocked_; }

  // Bits 0..3 correspond to Stop, Low, Normal and High. Stop or a chord
  // immediately cancels every request until all keys have been released.
  int poll(uint8_t mask, uint32_t now) {
    if (mask != last_) {
      last_ = mask;
      changed_ = now;
    }
    if ((mask & 1U) || (mask & (mask - 1U))) {
      if (!blocked_) {
        blocked_ = true;
        return 0;
      }
    }
    if (uint32_t(now - changed_) < debounceMs) return noPress;
    if (blocked_) {
      if (mask == 0) { blocked_ = false; stable_ = 0; }
      return noPress;
    }
    if (mask == stable_) return noPress;
    stable_ = mask;
    return mask == 2 ? 33 : mask == 4 ? 66 : mask == 8 ? 100 : noPress;
  }
};
}  // namespace fan
