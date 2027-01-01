// Finds out which screen is fitted. Shared by the menu, MeshCore and Meshtastic.
// The touch LCD is used unless an OLED answers on GPIO 21 (SDA) / 2 (SCL) and no LCD answers.
#pragma once
#include <Arduino.h>
#include <nvs.h>

namespace screens {
static uint8_t oled_addr = 0;   // 0 = no OLED found

// Ask for an I2C address by hand, before any I2C driver starts.
static bool probeI2C(uint8_t addr, int SDA_ = 21, int SCL_ = 2) {
  auto sda = [=](bool v) { digitalWrite(SDA_, v); delayMicroseconds(6); };
  auto scl = [=](bool v) { digitalWrite(SCL_, v); delayMicroseconds(6); };
  pinMode(SDA_, INPUT_PULLUP); pinMode(SCL_, INPUT_PULLUP);
  delayMicroseconds(200);
  if (!digitalRead(SDA_) || !digitalRead(SCL_)) return false;
  digitalWrite(SDA_, HIGH); digitalWrite(SCL_, HIGH);
  pinMode(SDA_, OUTPUT_OPEN_DRAIN | PULLUP | INPUT); pinMode(SCL_, OUTPUT_OPEN_DRAIN | PULLUP | INPUT);
  sda(1); scl(1); sda(0); scl(0);                                    // start
  for (int i = 7; i >= 0; i--) { sda((addr << 1) >> i & 1); scl(1); scl(0); }
  sda(1); scl(1);
  bool ack = !digitalRead(SDA_);
  scl(0); sda(0); scl(1); sda(1);                                    // stop
  pinMode(SDA_, INPUT_PULLUP); pinMode(SCL_, INPUT_PULLUP);
  return ack;
}

// The LCD itself does not answer questions, but the touch chip on the same module does.
// Ask it for one reading: with nothing connected, the pulled-up data line reads as all ones.
static uint16_t touchReply() {
  const int MISO_ = 3, TCS = 8, SCK_ = 10, MOSI_ = 11, CS = 14;
  for (int p : { TCS, CS }) { digitalWrite(p, HIGH); pinMode(p, OUTPUT); digitalWrite(p, HIGH); }
  for (int p : { SCK_, MOSI_ }) { pinMode(p, OUTPUT); digitalWrite(p, LOW); }
  pinMode(MISO_, INPUT_PULLUP);
  delayMicroseconds(50);
  digitalWrite(TCS, LOW);
  uint16_t v = 0;
  for (int i = 0; i < 24; i++) {
    digitalWrite(MOSI_, i < 8 ? 0x90 >> (7 - i) & 1 : 0); delayMicroseconds(3);
    digitalWrite(SCK_, HIGH); delayMicroseconds(3);
    digitalWrite(SCK_, LOW); delayMicroseconds(3);
    if (i >= 8) v = v << 1 | digitalRead(MISO_);
  }
  digitalWrite(TCS, HIGH);
  return v;
}
static bool hasLcd() {
  for (int i = 0; i < 3; i++) if (touchReply() != 0xFFFF) return true;
  return false;
}

// True = use the OLED. Call once, before the screens and I2C start.
static bool useOled() {
  pinMode(48, OUTPUT); digitalWrite(48, LOW);   // the RGB LED listens to this pin: keep it quiet
  nvs_handle_t h; uint8_t test = 0;
  if (nvs_open("arsakn", NVS_READWRITE, &h) == ESP_OK) {
    if (nvs_get_u8(h, "oledtest", &test) == ESP_OK) { nvs_erase_key(h, "oledtest"); nvs_commit(h); }   // one start only, set over USB from the menu
    nvs_close(h);
  }
  oled_addr = probeI2C(0x3C) ? 0x3C : probeI2C(0x3D) ? 0x3D : 0;
  if (test) return true;
  return oled_addr && !hasLcd();
}
}

#ifdef OLED_DRAW
class Oled : public lgfx::LGFX_Device {
  lgfx::Panel_SSD1306 panel; lgfx::Bus_I2C bus;
public:
  void start() {
    { auto c = bus.config(); c.i2c_port = 1; c.freq_write = 400000; c.freq_read = 400000; c.pin_sda = 21; c.pin_scl = 2;
      c.i2c_addr = screens::oled_addr ? screens::oled_addr : 0x3C; bus.config(c); panel.setBus(&bus); }
    { auto c = panel.config(); c.panel_width = 128; c.panel_height = 64; c.memory_width = 128; c.memory_height = 64; c.offset_rotation = 2; panel.config(c); }
    setPanel(&panel);
    if (screens::oled_addr) { init(); setBrightness(90); }
  }
};
// Send the small screen over USB, doubled in size on a 320x240 picture.
static void oledShot(LGFX_Sprite &c) {
  Serial.print("SHOT");
  uint8_t row[640];
  for (int y = 0; y < 240; y++) {
    for (int x = 0; x < 320; x++) {
      int a = (x - 32) >> 1, b = (y - 56) >> 1;
      bool in = a >= 0 && a < 128 && b >= 0 && b < 64;
      uint16_t v = in ? (c.readPixelValue(a, b) ? 0xFFFF : 0) : 0x2945;
      row[x * 2] = v >> 8; row[x * 2 + 1] = v;
    }
    Serial.write(row, sizeof(row));
  }
  Serial.flush();
}
#endif
