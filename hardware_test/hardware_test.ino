// Wiring test: ILI9341 screen + XPT2046 touch + Ra-02 (SX1278). Never transmits on LoRa.
// Screen: backlight blinks 3x, then red/green/blue/white, then three result boxes:
//   box 1 = LoRa chip + reset, box 2 = DIO0, box 3 = DIO1 (green = pass, red = fail)
// After that, touching the screen draws dots. Results repeat on serial at 115200.
#include <SPI.h>

const int T_CS = 14, T_RST = 13, T_DC = 12, T_MOSI = 11, T_SCK = 10, T_BL = 9, T_MISO = 3;
const int P_CS = 8, P_IRQ = 18;
const int L_SCK = 7, L_MISO = 6, L_MOSI = 5, L_NSS = 4, L_RST = 15, L_DIO0 = 16, L_DIO1 = 17;

SPIClass tft(HSPI), lora(FSPI);
const SPISettings TFT_W(20000000, MSBFIRST, SPI_MODE0), TFT_R(2000000, MSBFIRST, SPI_MODE0);
const SPISettings TOUCH(1000000, MSBFIRST, SPI_MODE0), LORA(1000000, MSBFIRST, SPI_MODE0);
const uint16_t RED = 0xF800, GREEN = 0x07E0, BLUE = 0x001F, WHITE = 0xFFFF, BLACK = 0;

String report;
void say(const String &s) { Serial.println(s); Serial0.println(s); }
void result(const String &s) { report += s + "\n"; say(s); }

// ---- screen ----
void cmd(uint8_t c, std::initializer_list<uint8_t> d = {}) {
  tft.beginTransaction(TFT_W);
  digitalWrite(T_CS, LOW);
  digitalWrite(T_DC, LOW); tft.transfer(c); digitalWrite(T_DC, HIGH);
  for (uint8_t b : d) tft.transfer(b);
  digitalWrite(T_CS, HIGH);
  tft.endTransaction();
}
uint8_t tftRead(uint8_t c) {
  tft.beginTransaction(TFT_R);
  digitalWrite(T_CS, LOW);
  digitalWrite(T_DC, LOW); tft.transfer(c); digitalWrite(T_DC, HIGH);
  uint8_t v = tft.transfer(0);
  digitalWrite(T_CS, HIGH);
  tft.endTransaction();
  return v;
}
void fill(int x, int y, int w, int h, uint16_t col) {
  int x2 = x + w - 1, y2 = y + h - 1;
  cmd(0x2A, {uint8_t(x >> 8), uint8_t(x), uint8_t(x2 >> 8), uint8_t(x2)});
  cmd(0x2B, {uint8_t(y >> 8), uint8_t(y), uint8_t(y2 >> 8), uint8_t(y2)});
  tft.beginTransaction(TFT_W);
  digitalWrite(T_CS, LOW);
  digitalWrite(T_DC, LOW); tft.transfer(0x2C); digitalWrite(T_DC, HIGH);
  for (long n = (long)w * h; n > 0; n--) tft.transfer16(col);
  digitalWrite(T_CS, HIGH);
  tft.endTransaction();
}
void screenInit() {
  digitalWrite(T_RST, LOW); delay(20); digitalWrite(T_RST, HIGH); delay(150);
  cmd(0x01); delay(150);
  cmd(0xC0, {0x23}); cmd(0xC1, {0x10}); cmd(0xC5, {0x3E, 0x28}); cmd(0xC7, {0x86});
  cmd(0x36, {0x48}); cmd(0x3A, {0x55}); cmd(0xB1, {0x00, 0x18}); cmd(0xB6, {0x08, 0x82, 0x27});
  cmd(0x11); delay(150);
  cmd(0x29); delay(20);
}

// ---- touch ----
uint16_t xptRead(uint8_t c) {
  tft.beginTransaction(TOUCH);
  digitalWrite(P_CS, LOW);
  tft.transfer(c);
  uint16_t v = tft.transfer16(0) >> 3;
  digitalWrite(P_CS, HIGH);
  tft.endTransaction();
  return v;
}

// ---- LoRa ----
uint8_t lr(uint8_t reg, uint8_t val = 0, bool wr = false) {
  lora.beginTransaction(LORA);
  digitalWrite(L_NSS, LOW);
  lora.transfer(wr ? reg | 0x80 : reg);
  uint8_t v = lora.transfer(val);
  digitalWrite(L_NSS, HIGH);
  lora.endTransaction();
  return v;
}
void lw(uint8_t reg, uint8_t val) { lr(reg, val, true); }
bool rises(int pin) {
  for (uint32_t t = millis(); millis() - t < 500;) if (digitalRead(pin)) return true;
  return false;
}
void loraReset() { digitalWrite(L_RST, LOW); delay(10); digitalWrite(L_RST, HIGH); delay(20); }

String report0;
void loraTest() {
  report = report0;
  loraReset();
  uint8_t ver = lr(0x42);
  lw(0x06, 0x55); bool wrote = lr(0x06) == 0x55;   // frequency register, resets to 0x6C
  loraReset(); bool rst = wrote && lr(0x06) == 0x6C;
  bool chip = ver == 0x12;
  result("LORA chip id=0x" + String(ver, HEX) + (chip ? "  OK" : "  FAIL (expected 0x12)"));
  result(String("LORA reset line ") + (rst ? "OK" : "FAIL"));

  bool d0 = false, d1 = false;
  if (chip) {
    lw(0x01, 0x00); delay(10); lw(0x01, 0x80); delay(10); lw(0x01, 0x81); delay(10); // LoRa standby
    lw(0x40, 0x80); lw(0x12, 0xFF);
    bool low0 = !digitalRead(L_DIO0);
    lw(0x01, 0x87); d0 = rises(L_DIO0) && low0;                 // channel scan done -> DIO0
    lw(0x01, 0x81); delay(5); lw(0x40, 0x00); lw(0x12, 0xFF);
    bool low1 = !digitalRead(L_DIO1);
    lw(0x01, 0x86); d1 = rises(L_DIO1) && low1;                 // receive timeout -> DIO1
    lw(0x01, 0x81); lw(0x12, 0xFF); lw(0x01, 0x80);
  }
  result(String("LORA DIO0 ") + (d0 ? "OK" : "FAIL"));
  result(String("LORA DIO1 ") + (d1 ? "OK" : "FAIL"));

  // Is anything driving MISO while the chip is selected?
  digitalWrite(L_NSS, LOW);
  gpio_set_pull_mode((gpio_num_t)L_MISO, GPIO_PULLUP_ONLY); delay(2); bool up = digitalRead(L_MISO);
  gpio_set_pull_mode((gpio_num_t)L_MISO, GPIO_PULLDOWN_ONLY); delay(2); bool dn = digitalRead(L_MISO);
  gpio_set_pull_mode((gpio_num_t)L_MISO, GPIO_FLOATING);
  digitalWrite(L_NSS, HIGH);
  // A powered SX1278 pulls its own reset line up.
  pinMode(L_RST, INPUT_PULLDOWN); delay(5); int mv = analogReadMilliVolts(L_RST);
  pinMode(L_RST, OUTPUT); digitalWrite(L_RST, HIGH); delay(10);
  result(String("LORA MISO ") + (up && !dn ? "not driven by the module" : up ? "held high" : "held low") +
         ", reset line idles at " + mv + " mV");
  fill(10, 10, 66, 66, chip && rst ? GREEN : RED);
  fill(87, 10, 66, 66, d0 ? GREEN : RED);
  fill(164, 10, 66, 66, d1 ? GREEN : RED);
}

void setup() {
  for (int p : {T_CS, T_RST, T_DC, P_CS, L_NSS, L_RST}) { pinMode(p, OUTPUT); digitalWrite(p, HIGH); }
  pinMode(T_BL, OUTPUT);
  pinMode(P_IRQ, INPUT_PULLUP);
  pinMode(L_DIO0, INPUT_PULLDOWN);
  pinMode(L_DIO1, INPUT_PULLDOWN);
  Serial.begin(115200); Serial0.begin(115200);
  delay(1500);
  say("=== hardware test ===");
  for (int i = 0; i < 3; i++) { digitalWrite(T_BL, HIGH); delay(400); digitalWrite(T_BL, LOW); delay(400); }
  digitalWrite(T_BL, HIGH);

  tft.begin(T_SCK, T_MISO, T_MOSI, -1);
  lora.begin(L_SCK, L_MISO, L_MOSI, -1);

  screenInit();
  uint8_t pw = tftRead(0x0A), fmt = tftRead(0x0C);   // expect 0x9C and 0x05 / 0x55
  result("SCREEN power=0x" + String(pw, HEX) + " format=0x" + String(fmt, HEX) +
         ((pw & 0x04) && pw != 0xFF ? "  replies: OK" : "  no valid reply"));
  for (uint16_t c : {RED, GREEN, BLUE, WHITE}) { fill(0, 0, 240, 320, c); delay(700); }

  report0 = report;
  fill(0, 0, 240, 320, BLACK);
  loraTest();
  say("Now touch the screen.");
}

void loop() {
  static uint32_t last = 0;
  bool irq = !digitalRead(P_IRQ);                                // read before the SPI commands mask it
  int z = xptRead(0xB1);
  if (z > 100 && z < 4090) {
    int x = xptRead(0xD1), y = xptRead(0x91);
    say("TOUCH x=" + String(x) + " y=" + String(y) + " z=" + String(z) + " irq=" + (irq ? "low" : "HIGH"));
    int sx = constrain(map(x, 300, 3800, 234, 0), 0, 234), sy = constrain(map(y, 300, 3800, 0, 314), 0, 314);
    fill(sx, sy, 6, 6, WHITE);
  }
  xptRead(0x80);                                               // re-enable the touch interrupt
  if (millis() - last > 2000) { last = millis(); loraTest(); }
  delay(20);
}
