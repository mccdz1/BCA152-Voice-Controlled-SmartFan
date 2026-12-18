#include "fan_control.h"
#include <cassert>
#include <cstdio>
#include <climits>

using fan::Controller;
using fan::Buttons;

static void tiers() {
  assert(fan::normalize(INT_MIN) == 0 && fan::normalize(INT_MAX) == 100);
  for (int p = -5; p <= 105; ++p) {
    const int wanted = p < 1 ? 0 : p < 34 ? 33 : p < 67 ? 66 : 100;
    assert(fan::normalize(p) == wanted);
    assert(fan::channel(wanted) == (p < 1 ? 0 : p < 34 ? 1 : p < 67 ? 2 : 3));
  }
  Controller c;
  c.power(true); assert(c.target() == 33);
  c.adjust(10); assert(c.target() == 66);
  c.adjust(5); assert(c.target() == 100);
  c.power(true); assert(c.target() == 100);
  c.adjust(-10); assert(c.target() == 66);
  c.adjust(-1); assert(c.target() == 33);
  c.adjust(-100); assert(c.target() == 0);
  c.adjust(100); c.power(false); assert(c.target() == 0);
}

static void switching() {
  Controller c;
  assert(c.applied() == 0 && c.target() == 0);
  c.request(20);
  assert(!c.tick(249) && c.applied() == 0);
  assert(c.tick(250) && c.applied() == 33);
  c.request(33); assert(!c.tick(400));
  c.request(50); assert(c.tick(500) && c.applied() == 0);
  c.request(100);
  assert(!c.tick(749) && c.applied() == 0);
  assert(c.tick(750) && c.applied() == 100);
  c.request(1); assert(c.tick(751) && c.applied() == 0);
  c.request(0); assert(!c.tick(1100) && c.applied() == 0);
  c.request(100); assert(c.tick(1200));
  c.request(0); assert(c.tick(1250) && c.applied() == 0);
  c.request(33); assert(!c.tick(1260));
  assert(c.tick(1500) && c.applied() == 33);
  c.request(100); assert(c.tick(UINT32_MAX - 100) && c.applied() == 0);
  assert(!c.tick(148) && c.tick(149) && c.applied() == 100);
}

static void buttons() {
  Buttons k;
  assert(k.poll(2, 0) == -1 && k.poll(0, 9) == -1);
  assert(k.poll(2, 11) == -1 && k.poll(2, 40) == -1);
  assert(k.poll(2, 41) == 33 && k.poll(2, 800) == -1);
  assert(k.poll(10, 801) == 0 && k.blocked());
  assert(k.poll(8, 900) == -1 && k.poll(8, 990) == -1);
  assert(k.poll(0, 1000) == -1 && k.poll(0, 1030) == -1 && !k.blocked());
  assert(k.poll(4, 1100) == -1 && k.poll(4, 1130) == 66);
  assert(k.poll(1, 1131) == 0 && k.blocked());
  k.poll(0, 1140); k.poll(0, 1170);
  assert(k.poll(8, UINT32_MAX - 15) == -1 && k.poll(8, 14) == 100);
  for (unsigned m = 1; m < 16; ++m) {
    if (m == 2 || m == 4 || m == 8) continue;
    Buttons chord;
    assert(chord.poll(m, 500) == 0 && chord.blocked());
  }
}

int main() {
  tiers(); switching(); buttons();
  std::puts("PASS: speed boundaries, power, relative commands, 250 ms all-off interval,");
  std::puts("stop cancellation, debounce, held buttons, conflicting buttons and timer rollover.");
}
