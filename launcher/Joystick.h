// Two-wire 5-way joystick (a different resistor per direction) between GPIO 1 and GND, 10k from GPIO 1 to 3.3V.
// The menu learns the voltages once and keeps them; the apps only use the joystick after that.
#pragma once
#include <Arduino.h>
#include <nvs.h>
#include <driver/gpio.h>

namespace joy {
enum Key : uint8_t { NONE, UP, DOWN, LEFT, RIGHT, OK };
struct Levels { uint16_t idle, key[6]; };   // millivolts; key[] is indexed by Key
static Levels lv;
static bool ready = false;
static Key fake = NONE;                     // for tests over USB

// Read with the chip's own pull-up off, so the menu and both apps see the same voltage whatever their
// Arduino version does with it. In between it is on, which keeps a pin with nothing connected from drifting.
static int level() {
  analogReadMilliVolts(1);                  // sets the pin up
  gpio_pullup_dis(GPIO_NUM_1);
  delayMicroseconds(150);
  int v = 0;
  for (int i = 0; i < 4; i++) v += analogReadMilliVolts(1);
  gpio_pullup_en(GPIO_NUM_1);
  return v / 4;
}
static bool load() {
  nvs_handle_t h; size_t n = sizeof(lv);
  ready = false;
  if (nvs_open("arsakn", NVS_READONLY, &h) == ESP_OK) {
    ready = nvs_get_blob(h, "joystick2", &lv, &n) == ESP_OK && n == sizeof(lv);
    nvs_close(h);
  }
  return ready;
}
static bool save() {
  nvs_handle_t h; bool ok = false;
  if (nvs_open("arsakn", NVS_READWRITE, &h) == ESP_OK) {
    ok = nvs_set_blob(h, "joystick2", &lv, sizeof(lv)) == ESP_OK && nvs_commit(h) == ESP_OK;
    nvs_close(h);
  }
  return ready = ok;
}
// Which direction a reading belongs to. Anything not close to a learned voltage counts as nothing pressed,
// so a dip on the wire (the radio sending, a loose contact) is not taken for a press.
// The apps read about 4% lower than the menu, where the voltages were learned (the radios load the supply),
// so a reading may be further below its learned voltage than above it.
static Key nearest(int mv) {
  int best = 1000; Key k = NONE;
  for (int i = UP; i <= OK; i++) {
    int d = mv - (lv.key[i] - lv.key[i] / 50);          // expected about 2% low: between menu and apps
    int room = 60 + lv.key[i] / 25;                     // 70 mV for UP to 163 mV for the centre
    if (abs(d) < room && abs(d) < best) { best = abs(d); k = (Key)i; }
  }
  return k;
}
static Key sample() {
  int a = level(), b = level();
  return abs(a - b) > 40 ? NONE : nearest((a + b) / 2);
}
// The direction held now: the same answer for 40 ms, over at least three readings.
static Key state() {
  static Key seen = NONE, now = NONE; static uint32_t since = 0; static int count = 0;
  Key k = ready ? sample() : NONE;
  if (k != seen) { seen = k; since = millis(); count = 1; }
  else if (++count >= 3 && millis() - since >= 40) now = k;
  return now;
}
static uint32_t held_since = 0;
// One event per press; directions repeat while held.
static Key read() {
  static Key last = NONE; static uint32_t next = 0;
  if (fake != NONE) { Key f = fake; fake = NONE; return f; }
  Key k = state();
  if (k != last) { last = k; held_since = millis(); next = millis() + 500; return k; }
  if (k != NONE && k != OK && (int32_t)(millis() - next) >= 0) { next = millis() + 180; return k; }
  return NONE;
}
}
