// ARS-AKN startup menu: choose Meshtastic or MeshCore.
// Touch a card to start it, or tap BOOT to switch cards and hold BOOT to start.
// The power button puts everything to sleep; BOOT or RST turns it back on.
// Each firmware points the ESP32 back to this menu, so RST always returns here.
#define LGFX_USE_V1
#include <LovyanGFX.hpp>
#include <Preferences.h>
#include <esp_ota_ops.h>
#include <SPI.h>
#include <driver/rtc_io.h>
#include <esp_sleep.h>
#define OLED_DRAW
#include "FindScreen.h"
#include "Joystick.h"
#include "Arial10.h"

class Screen : public lgfx::LGFX_Device {
  lgfx::Panel_ILI9341 panel; lgfx::Bus_SPI bus; lgfx::Light_PWM light; lgfx::Touch_XPT2046 touch;
public:
  Screen() {
    { auto c = bus.config(); c.spi_host = SPI3_HOST; c.freq_write = 40000000; c.freq_read = 16000000;
      c.pin_sclk = 10; c.pin_mosi = 11; c.pin_miso = 3; c.pin_dc = 12; c.dma_channel = SPI_DMA_CH_AUTO; c.use_lock = true;
      bus.config(c); panel.setBus(&bus); }
    { auto c = panel.config(); c.pin_cs = 14; c.pin_rst = 13; c.panel_width = 240; c.panel_height = 320;
      c.offset_rotation = 1; c.invert = false; c.rgb_order = false; c.bus_shared = true; panel.config(c); }
    { auto c = light.config(); c.pin_bl = 9; c.freq = 44000; c.pwm_channel = 7; light.config(c); panel.setLight(&light); }
    { auto c = touch.config(); c.spi_host = SPI3_HOST; c.freq = 2500000; c.pin_sclk = 10; c.pin_mosi = 11; c.pin_miso = 3;
      c.pin_cs = 8; c.pin_int = 18; c.bus_shared = true; c.x_min = 300; c.x_max = 3900; c.y_min = 300; c.y_max = 3900;
      c.offset_rotation = 6; touch.config(c); panel.setTouch(&touch); }
    setPanel(&panel);
  }
};

Screen lcd;
LGFX_Sprite cv(&lcd);
Preferences prefs;
Oled oled;
LGFX_Sprite ov(&oled);
uint16_t atStart = 0;
bool small = false; // using the OLED instead of the touch LCD

struct App { const char *name; esp_partition_subtype_t slot; uint32_t color; const esp_partition_t *part; bool ready; };
App apps[2] = {{"Meshtastic", ESP_PARTITION_SUBTYPE_APP_OTA_0, 0x3DDC84, nullptr, false},
               {"MeshCore", ESP_PARTITION_SUBTYPE_APP_OTA_1, 0x4DA3FF, nullptr, false}};

const uint32_t BG = 0x0A0D12, CARD = 0x171C24, CARD_ON = 0x202833, INK = 0xF4F7FA, MUTED = 0x8B97A6, ACCENT = 0xFF7A45;
const int CARD_Y = 58, CARD_W = 146, CARD_H = 134, BTN = 0;
const uint32_t WAIT_MS = 6000;
const int POWER = 2, PX = 290, PY = 30; // power button
RTC_DATA_ATTR bool wasOff = false;
int sel = 0, pressed = -1;
bool counting = false;
int joyIdle = 0;      // millivolts with nothing pressed
bool onPower = false; // joystick is on the power button
uint32_t started = 0;
String notice;

int cardX(int i) { return i ? 166 : 8; }

uint32_t mix(uint32_t a, uint32_t b, int t) { // t = 0..255
  uint32_t r = 0;
  for (int s = 0; s < 24; s += 8) { int x = (a >> s) & 255, y = (b >> s) & 255; r |= uint32_t(x + (y - x) * t / 255) << s; }
  return r;
}

// Smooth text: draw the glyphs k times too large in one colour, then average down.
int text(const String &s, int x, int y, const lgfx::IFont *f, int k, uint32_t col, uint32_t bg, float align = 0) {
  static LGFX_Sprite m;
  m.setColorDepth(1); m.setFont(f);
  int W = m.textWidth(s) + 2 * k, H = m.fontHeight(), w = W / k + 1, h = H / k + 1;
  if (!m.createSprite(w * k, h * k)) return 0;
  m.setFont(f); m.fillScreen(0); m.setTextColor(1); m.setCursor(k / 2, 0); m.print(s);
  x -= int(w * align);
  for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) {
    int n = 0;
    for (int b = 0; b < k; b++) for (int a = 0; a < k; a++) n += m.readPixelValue(i * k + a, j * k + b) ? 1 : 0;
    if (n) cv.drawPixel(x + i, y + j, mix(bg, col, n * 255 / (k * k)));
  }
  m.deleteSprite();
  return w;
}
#define BIG &fonts::FreeSansBold24pt7b
#define REG &fonts::FreeSans24pt7b

// ARS-AKN wordmark, dash in the accent colour. Returns its width.
int logo(int x, int y, int k, bool draw, uint32_t ink, uint32_t dash) {
  cv.setFont(BIG);
  int a = cv.textWidth("ARS") / k, b = cv.textWidth("AKN") / k, gap = 36 / k, h = cv.fontHeight() / k;
  if (draw) {
    text("ARS", x, y, BIG, k, ink, BG);
    cv.fillSmoothRoundRect(x + a + gap / 3 + 1, y + h * 46 / 100, gap - gap / 4, max(3, 8 / k), max(1, 4 / k), dash);
    text("AKN", x + a + gap + gap / 3 + 1, y, BIG, k, ink, BG);
  }
  return a + b + gap + gap / 3 + 1;
}

void icon(int i, int cx, int cy, uint32_t c, uint32_t bg) {
  cv.fillSmoothCircle(cx, cy, 27, mix(bg, c, 46));
  if (i == 0) { // linked nodes
    int p[4][2] = {{cx - 13, cy + 8}, {cx - 3, cy - 11}, {cx + 5, cy + 7}, {cx + 14, cy - 8}};
    for (int n = 0; n < 3; n++) cv.drawWideLine(p[n][0], p[n][1], p[n + 1][0], p[n + 1][1], 1.6f, c);
    for (auto &q : p) cv.fillSmoothCircle(q[0], q[1], 4, c);
  } else {      // core with orbiting nodes
    cv.fillSmoothCircle(cx, cy, 16, c); cv.fillSmoothCircle(cx, cy, 14, mix(bg, c, 46));
    cv.fillSmoothCircle(cx, cy, 7, c);
    int p[3][2] = {{cx, cy - 15}, {cx - 13, cy + 8}, {cx + 13, cy + 8}};
    for (auto &q : p) cv.fillSmoothCircle(q[0], q[1], 4, c);
  }
}

void render() {
  cv.fillScreen(BG);
  logo(12, 14, 2, true, INK, ACCENT);
  uint32_t pb = pressed == POWER || onPower ? 0x5A2A20 : CARD, pc = pressed == POWER || onPower ? ACCENT : INK;
  cv.fillSmoothCircle(PX, PY, 19, pb);
  cv.fillSmoothCircle(PX, PY + 1, 9, pc); cv.fillSmoothCircle(PX, PY + 1, 7, pb);
  cv.fillRect(PX - 4, PY - 10, 9, 8, pb);
  cv.drawWideLine(PX, PY - 10, PX, PY - 1, 1.2f, pc);
  for (int i = 0; i < 2; i++) {
    App &a = apps[i];
    bool on = i == sel && a.ready;
    int in = pressed == i ? 3 : 0, x = cardX(i) + in, y = CARD_Y + in, w = CARD_W - 2 * in, h = CARD_H - 2 * in;
    uint32_t c = a.ready ? a.color : 0x5A6472, bg = on ? CARD_ON : CARD;
    if (on) { cv.fillSmoothRoundRect(x, y, w, h, 18, c); cv.fillSmoothRoundRect(x + 2, y + 2, w - 4, h - 4, 16, bg); }
    else cv.fillSmoothRoundRect(x, y, w, h, 18, bg);
    icon(i, x + w / 2, y + 40, c, bg);
    text(a.name, x + w / 2, y + 74, BIG, 3, a.ready ? INK : MUTED, bg, .5f);
    text(a.ready ? "Tap to start" : "Not installed", x + w / 2, y + 101, REG, 3, on ? c : MUTED, bg, .5f);
  }
  uint32_t ms = counting ? min<uint32_t>(millis() - started, WAIT_MS) : 0;
  String s = notice.length() ? notice
           : counting ? String("Starting ") + apps[sel].name + " in " + ((WAIT_MS - ms) / 1000 + 1)
           : apps[0].ready || apps[1].ready ? "Choose a network" : "No radio firmware installed yet";
  text(s, 160, 202, REG, 3, notice.length() ? ACCENT : MUTED, BG, .5f);
  if (counting) {
    cv.fillSmoothRoundRect(60, 226, 200, 5, 2, CARD_ON);
    cv.fillSmoothRoundRect(60, 226, max<int>(5, 200 * ms / WAIT_MS), 5, 2, apps[sel].color);
  }
  cv.pushSprite(0, 0);
}

// ---------- OLED version: short press on BOOT moves, long press selects ----------

void smallText(const char *a, const char *b) {
  ov.fillScreen(0); ov.setTextColor(1); ov.setTextDatum(middle_center);
  ov.setFont(&fonts::FreeSansBold9pt7b); ov.drawString(a, 64, 24);
  ov.setFont(&fonts::Font0); ov.drawString(b, 64, 50);
  ov.pushSprite(0, 0);
}
void renderSmall() { // same look as the apps' OLED pages
  ov.fillScreen(0); ov.setFont(&arial10);
  ov.fillRoundRect(0, 0, 128, 12, 2, 1); ov.setTextColor(0);
  ov.setTextDatum(top_center); ov.drawString("ARS-AKN", 64, 2);
  if (counting) { ov.setTextDatum(top_right); ov.drawString(String((WAIT_MS - min<uint32_t>(millis() - started, WAIT_MS)) / 1000 + 1) + "s", 125, 2); }
  for (int i = 0; i < 3; i++) {
    int y = 14 + i * 12;
    if (i == sel) ov.fillRoundRect(0, y, 128, 12, 2, 1);
    ov.setTextColor(i == sel ? 0 : 1); ov.setTextDatum(top_left);
    ov.drawString(i == 2 ? "Shut down" : String(apps[i].name) + (apps[i].ready ? "" : " (not installed)"), 4, y + 2);
  }
  ov.setTextColor(1); ov.setTextDatum(top_center);
  ov.drawString(notice.length() ? "App is damaged" : joy::ready ? "Centre button starts" : "Press: next   Hold: start", 64, 53);
  ov.pushSprite(0, 0);
}

void launch(int i, bool show) {
  App &a = apps[i];
  if (!a.ready) return;
  esp_err_t e = esp_ota_set_boot_partition(a.part); // also verifies the image
  if (e != ESP_OK) { a.ready = false; counting = false; notice = String(a.name) + " is damaged, reinstall it"; return; }
  prefs.putInt("last", i);
  if (show && small) { smallText(a.name, "Starting..."); delay(500); }
  else if (show) {
    cv.fillScreen(BG);
    icon(i, 160, 90, a.color, BG);
    text(String("Starting ") + a.name, 160, 132, BIG, 3, INK, BG, .5f);
    cv.pushSprite(0, 0);
    delay(500);
    for (int b = 200; b >= 0; b -= 20) { lcd.setBrightness(b); delay(12); }
  }
  ESP.restart();
}

// Deep sleep with the screen, backlight and LoRa radio off.
void shutdown() {
  if (small) {
    smallText("Good night", "BOOT turns it on"); delay(1500);
    if (screens::oled_addr) oled.sleep();
  } else {
  cv.fillScreen(BG);
  text("Shutting down", 160, 88, BIG, 2, INK, BG, .5f);
  text("Press BOOT to turn on", 160, 126, REG, 3, MUTED, BG, .5f);
  cv.pushSprite(0, 0);
  delay(1500);
  for (int b = 200; b >= 0; b -= 10) { lcd.setBrightness(b); delay(15); }
  lcd.sleep();
  }
  pinMode(4, OUTPUT); digitalWrite(4, HIGH);
  SPI.begin(7, 6, 5, -1);
  SPI.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
  digitalWrite(4, LOW); SPI.transfer(0x81); SPI.transfer(0x00); digitalWrite(4, HIGH); // SX1278 sleep mode
  SPI.endTransaction();
  pinMode(9, OUTPUT); digitalWrite(9, LOW);
  rtc_gpio_hold_en(GPIO_NUM_9); // keep the backlight off
  rtc_gpio_hold_en(GPIO_NUM_4); // keep the radio deselected
  while (!digitalRead(BTN)) delay(10);
  esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH, ESP_PD_OPTION_ON);
  rtc_gpio_pullup_en(GPIO_NUM_0); rtc_gpio_pulldown_dis(GPIO_NUM_0);
  esp_sleep_enable_ext0_wakeup(GPIO_NUM_0, 0);
  wasOff = true;
  esp_deep_sleep_start();
}

void splash() {
  for (int f = 0; f <= 12; f++) {
    cv.fillScreen(BG);
    int w = logo(0, 0, 1, false, 0, 0), t = f * 255 / 12;
    logo(160 - w / 2, 84, 1, true, mix(BG, INK, t), mix(BG, ACCENT, t));
    int l = 120 * f / 12;
    cv.fillSmoothRoundRect(160 - l / 2, 150, max(l, 4), 4, 2, ACCENT);
    cv.pushSprite(0, 0);
    lcd.setBrightness(200 * f / 12);
  }
  delay(700);
}

void setup() {
  Serial.begin(921600);
  rtc_gpio_hold_dis(GPIO_NUM_9); rtc_gpio_hold_dis(GPIO_NUM_4);
  rtc_gpio_deinit(GPIO_NUM_0);
  pinMode(BTN, INPUT_PULLUP);
  prefs.begin("arsakn");
  for (App &a : apps) {
    esp_app_desc_t d;
    a.part = esp_partition_find_first(ESP_PARTITION_TYPE_APP, a.slot, nullptr);
    a.ready = a.part && esp_ota_get_partition_description(a.part, &d) == ESP_OK;
  }
  sel = constrain(prefs.getInt("last", 0), 0, 1);
  if (!apps[sel].ready && apps[!sel].ready) sel = !sel;
  // A firmware restarting itself (after a settings change, or waking up) goes straight back in.
  esp_reset_reason_t why = esp_reset_reason();
  bool turnedOn = wasOff; wasOff = false; // woken from the power button: show the menu
  if (!turnedOn && (why == ESP_RST_SW || why == ESP_RST_DEEPSLEEP)) launch(sel, false);

  joy::load();
  for (int i = 0; i < 5; i++) { joyIdle = max(joyIdle, joy::level()); delay(2); }
  if (joyIdle < 2000) joyIdle = 3000; // held down while starting
  atStart = screens::touchReply();
  rgbLedWrite(48, 0, 0, 0);   // RGB LED off
  small = screens::useOled();
  if (small) {
    oled.start();
    ov.setColorDepth(1); ov.createSprite(128, 64);
    smallText("ARS-AKN", "Dual mesh radio"); delay(900);
    counting = apps[sel].ready; started = millis();
    return;
  }
  lcd.init();
  lcd.setBrightness(0);
  cv.setColorDepth(16);
  if (!cv.createSprite(320, 240)) Serial.println("no memory for screen buffer");
  splash();
  counting = apps[sel].ready && !notice.length();
  started = millis();
  render();
}

// ---------- joystick ----------

void ask(const char *a, const char *b) {
  if (small) return smallText(a, b);
  cv.fillScreen(BG);
  text("Joystick setup", 160, 50, REG, 3, MUTED, BG, .5f);
  text(a, 160, 92, BIG, 2, INK, BG, .5f);
  text(b, 160, 140, REG, 3, MUTED, BG, .5f);
  cv.pushSprite(0, 0);
}
// Wait for a steady reading on the wanted side of the line. -1 = gave up.
int steady(bool down, int line) {
  uint32_t end = millis() + 15000, since = 0; int ref = 0;
  while ((int32_t)(end - millis()) > 0) {
    int v = joy::level();
    if (!digitalRead(BTN)) return -1;
    if ((v < line) != down) since = 0;
    else if (!since || abs(v - ref) > 30) { since = millis(); ref = v; }
    else if (millis() - since > 250) return v;
    delay(10);
  }
  return -1;
}
// Learn the voltage of each direction. Runs by itself when an unknown joystick is pressed.
void learnJoystick(int idle) {
  const char *names[] = {"", "Press UP", "Press DOWN", "Press LEFT", "Press RIGHT", "Press the centre"};
  int line = idle - 100;
  joy::Levels n; n.idle = idle;
  ask("Let go", "Setting up joystick");
  bool ok = steady(false, line) >= 0;
  for (int k = joy::UP; ok && k <= joy::OK; k++) {
    const char *hint = "and hold for a moment";
    for (;;) {
      ask(names[k], hint);
      int v = steady(true, line);
      if (v < 0) { ok = false; break; }
      bool same = false;
      for (int i = joy::UP; i < k; i++) same |= abs(v - n.key[i]) < 50;
      Serial.printf("joystick %d: %d mV%s\n", k, v, same ? " (too close to another)" : "");
      ask("OK, let go", "");
      if (steady(false, line) < 0) { ok = false; break; }
      if (!same) { n.key[k] = v; break; }
      hint = "Same as before, try again";
    }
  }
  if (ok) { joy::lv = n; ok = joy::save(); }
  ask(ok ? "Joystick ready" : "Not saved", ok ? "Centre selects" : "Press it to try again");
  delay(1500);
  counting = apps[sel].ready; started = millis();
}
// Returns a key press, after handling setup.
joy::Key joystick() {
  static uint32_t low = 0;
  static bool gaveUp = false;
  if (!joy::ready) {
    bool down = joy::level() < joyIdle - 150;
    if (!down) { low = 0; gaveUp = false; }
    else if (!low) low = millis();
    else if (!gaveUp && millis() - low > 200) { learnJoystick(joyIdle); gaveUp = true; low = 0; }
    if (joy::fake == joy::NONE) return joy::NONE;
  }
  joy::Key k = joy::read();
  if (joy::state() == joy::LEFT && millis() - joy::held_since > 5000) { joy::ready = false; learnJoystick(joy::lv.idle); return joy::NONE; } // hold left: set up again
  if (k != joy::NONE) counting = false;
  return k;
}
bool joyCommand(int c) { // test presses over USB, and the live reading
  const char *keys = " udlrk"; const char *p = c > ' ' ? strchr(keys, c) : nullptr;
  if (p) joy::fake = (joy::Key)(p - keys);
  if (c == 'j') Serial.printf("joystick %d mV, idle %d, %s\n", joy::level(), joyIdle, joy::ready ? "set up" : "not set up");
  return p;
}

void loopSmall() {
  static uint32_t at = 0;
  static bool was = false, held = false;
  bool b = !digitalRead(BTN);
  if (b && !was) { at = millis(); counting = held = false; }
  if (b && !held && at && millis() - at > 900) { held = true; if (sel == 2) shutdown(); else launch(sel, true); }
  if (!b && was && !held && millis() - at > 30) { notice = ""; sel = (sel + 1) % 3; }
  was = b;
  joy::Key k = joystick();
  if (k == joy::UP || k == joy::DOWN) { notice = ""; sel = (sel + (k == joy::UP ? 2 : 1)) % 3; }
  if (k == joy::OK) { if (sel == 2) shutdown(); else launch(sel, true); }
  if (counting && millis() - started >= WAIT_MS) { counting = false; launch(sel, true); }
  renderSmall();
  int cmd = Serial.available() ? Serial.read() : -1;
  joyCommand(cmd);
  if (cmd == 's') oledShot(ov);
  if (cmd == 'o') prefs.putBool("oledtest", true);
  if (cmd == '1' || cmd == '2') launch(cmd - '1', true);
  delay(20);
}

void loop() {
  if (small) return loopSmall();
  static uint32_t lastTouch = 0, btnAt = 0;
  static bool btn = true;
  int32_t x, y;
  if (lcd.getTouch(&x, &y)) {
    if (!lastTouch) { counting = false; Serial.printf("touch %d %d\n", (int)x, (int)y); }
    lastTouch = millis();
    pressed = x >= 250 && y < CARD_Y - 4 ? POWER : -1;
    for (int i = 0; i < 2; i++)
      if (apps[i].ready && x >= cardX(i) && x < cardX(i) + CARD_W && y >= CARD_Y && y < CARD_Y + CARD_H) pressed = sel = i;
  } else if (lastTouch && millis() - lastTouch > 60) {
    lastTouch = 0;
    int p = pressed; pressed = -1;
    if (p == POWER) shutdown();
    else if (p >= 0) launch(p, true);
  }
  bool b = !digitalRead(BTN);
  if (b && !btn) { btnAt = millis(); counting = false; }
  if (b && btnAt && millis() - btnAt > 900) launch(sel, true);
  if (!b && btn && btnAt && millis() - btnAt > 30 && apps[!sel].ready) sel = !sel;
  btn = b;
  joy::Key k = joystick();
  if (k == joy::LEFT || k == joy::RIGHT) { int i = k == joy::RIGHT; onPower = false; if (apps[i].ready) sel = i; }
  if (k == joy::UP) onPower = true;
  if (k == joy::DOWN) onPower = false;
  if (k == joy::OK) { if (onPower) shutdown(); else launch(sel, true); }
  if (counting && millis() - started >= WAIT_MS) launch(sel, true);
  int cmd = Serial.available() ? Serial.read() : -1;
  joyCommand(cmd);
  if (cmd == 's') { // send a screenshot
    Serial.print("SHOT"); Serial.write((uint8_t *)cv.getBuffer(), 320 * 240 * 2); Serial.flush();
  }
  if (cmd == '1' || cmd == '2') launch(cmd - '1', true); // start an app over USB
  if (cmd == 'o') { // next app start behaves as if only an OLED were fitted
    prefs.putBool("oledtest", true); Serial.println("OLED test on");
  }
  if (cmd == 'O') { // show the OLED menu
    small = true; oled.start(); ov.setColorDepth(1); ov.createSprite(128, 64);
  }
  if (cmd == 'w') { // look for an OLED on any free pin; "pulled up" = something powered is wired there
    const int pins[] = {1, 2, 21, 47, 48, 38, 39, 40, 41, 42};
    for (int p : pins) { pinMode(p, INPUT_PULLDOWN); delay(2); Serial.printf("GPIO %d %s\n", p, digitalRead(p) ? "pulled up" : "-"); pinMode(p, INPUT); }
    for (int a : pins) for (int b : pins) if (a != b) for (int adr : {0x3C, 0x3D})
      if (screens::probeI2C(adr, a, b)) Serial.printf("OLED %02X found: SDA=%d SCL=%d\n", adr, a, b);
    Serial.println("search done");
  }
  if (cmd == 'i') { // which screens answer?
    Serial.printf("OLED %02X/%02X, touch chip %04X at start\n", screens::probeI2C(0x3C) ? 0x3C : 0, screens::probeI2C(0x3D) ? 0x3D : 0, atStart);
  }
  render();
  delay(5);
}
