// OLED version of the MeshCore screens, in the style of Meshtastic's small-screen pages.
// Joystick: left/right = page, up/down = move, centre = menu. BOOT: short = next, long = select.
// Included by UITask.cpp, whose helpers and message store it uses.
#include <functional>
#include <vector>
#include "Arial10.h"

enum SmallPage { P_HOME, P_MSG, P_CONTACTS, P_CHANNELS, P_LORA, P_PHONE, P_SETTINGS, P_COUNT };
static const char* page_names[P_COUNT] = { "Home", "Messages", "Contacts", "Channels", "LoRa", "Phone", "Settings" };
static const uint8_t page_icons[P_COUNT][8] = {
  { 0x18, 0x3C, 0x7E, 0xFF, 0x66, 0x66, 0x7E, 0x00 },   // house
  { 0xFF, 0xC3, 0xA5, 0x99, 0x81, 0x81, 0xFF, 0x00 },   // envelope
  { 0x18, 0x3C, 0x3C, 0x18, 0x7E, 0xFF, 0xFF, 0x00 },   // person
  { 0x24, 0x24, 0xFF, 0x24, 0x24, 0xFF, 0x24, 0x24 },   // hash
  { 0x81, 0xA5, 0xA5, 0x99, 0x18, 0x18, 0x18, 0x3C },   // antenna
  { 0x7E, 0x42, 0x42, 0x42, 0x42, 0x42, 0x5A, 0x7E },   // phone
  { 0x18, 0xDB, 0x7E, 0xE7, 0xE7, 0x7E, 0xDB, 0x18 },   // gear
};
static const uint8_t icon_bt[8] = { 0x10, 0x58, 0x34, 0x18, 0x34, 0x58, 0x10, 0x00 };
static const uint8_t icon_wifi[8] = { 0x3C, 0x42, 0x99, 0x24, 0x00, 0x18, 0x18, 0x00 };

enum SmallMode { M_PAGE, M_MENU, M_KEYS };
static SmallMode s_mode = M_PAGE;
static int s_page = P_HOME, s_sel[P_COUNT], s_scroll = 0;
static uint32_t s_nav_at = 0;
static struct { bool set; uint8_t channel, key[6]; } thread;   // the conversation on the Messages page

static struct { String title; std::vector<String> items; std::function<void(int)> done; int sel; } menu;
static struct { String title, text, err; int max, row, col, layer; std::function<const char*(const String&)> done; } keys;
static struct { String top, text; uint32_t until; uint8_t channel, key[6]; bool message; } banner;

// ---------- drawing helpers ----------

static const int ROW = 12, TOP = 14;
static String fit(String s, int w) {
  if (ov.textWidth(s) <= w) return s;
  while (s.length() && ov.textWidth(s + "..") > w) s.remove(s.length() - 1);
  return s + "..";
}
static void put(int x, int y, const String& s, lgfx::textdatum_t d = top_left) { ov.setTextDatum(d); ov.drawString(s, x, y); }
static void row(int i, const String& l, const String& r = "", bool sel = false) {
  int y = TOP + i * ROW, rw = r.length() ? ov.textWidth(r) + 6 : 0;
  if (sel) { ov.fillRoundRect(0, y, 128, ROW, 2, 1); ov.setTextColor(0); }
  put(3, y + 2, fit(l, 122 - rw));
  if (rw) put(125, y + 2, r, top_right);
  ov.setTextColor(1);
}
static int unreadAll() { int n = 0; for (int i = 0; i < store_.count(); i++) n += store_.at(i).state == MSG_UNREAD; return n; }
static void header(const String& title) {
  ov.fillRoundRect(0, 0, 128, 12, 2, 1);
  ov.setTextColor(0);
  if (conn != CONN_OFF) {
    bool up = conn == CONN_WIFI ? WiFi.status() == WL_CONNECTED : ui->hasConnection();
    if (up || millis() / 1000 % 2) ov.drawBitmap(3, 2, conn == CONN_WIFI ? icon_wifi : icon_bt, 8, 8, 0);
  }
  char t[12] = "--:--";
  if (clockSet()) timeText(now(), t, sizeof(t));
  int w = ov.textWidth(t);
  put(125, 2, t, top_right);
  int right = 125 - w;
  if (unreadAll()) { right -= 11; ov.drawBitmap(right, 2, page_icons[P_MSG], 8, 8, 0); }
  int half = min(64 - 14, right - 3 - 64);
  put(64, 2, fit(title, half * 2), top_center);
  ov.setTextColor(1);
}
static void list(int p, int n, std::function<void(int, String&, String&)> get, const char* empty1, const char* empty2) {
  if (!n) { put(64, 24, empty1, top_center); put(64, 38, empty2, top_center); return; }
  int& sel = s_sel[p]; sel = constrain(sel, 0, n - 1);
  int first = constrain(sel - 1, 0, max(0, n - 4));
  for (int i = 0; i < 4 && first + i < n; i++) { String l, r; get(first + i, l, r); row(i, l, r, first + i == sel); }
}

// ---------- opening menus, keyboard and banner ----------

static void openMenu(const String& title, std::vector<String> items, std::function<void(int)> done, int sel = 0) {
  menu.title = title; menu.items = std::move(items); menu.done = std::move(done); menu.sel = max(0, sel);
  s_mode = M_MENU; dirty = true;
}
static void openKeys(const String& title, const String& text, int max, std::function<const char*(const String&)> done) {
  keys.title = title; keys.text = text; keys.max = max; keys.err = ""; keys.row = 1; keys.col = 0; keys.layer = 0; keys.done = std::move(done);
  s_mode = M_KEYS; dirty = true;
}
static void smallBanner(const String& top, const String& text) {
  banner.top = top; banner.text = text; banner.until = millis() + 4000; banner.message = false; dirty = true;
}
static void smallGo(int p) { s_page = (p + P_COUNT) % P_COUNT; s_nav_at = millis(); s_scroll = 0; dirty = true; }
static bool inThread(uint8_t channel, const uint8_t* key) { return thread.set && thread.channel == channel && !memcmp(thread.key, key, 6); }
static bool smallReading(uint8_t channel, const uint8_t* key) {
  return screen_on && s_mode == M_PAGE && s_page == P_MSG && inThread(channel, key);
}
static void openThread(uint8_t channel, const uint8_t* key) {
  thread.set = true; thread.channel = channel; memcpy(thread.key, key, 6);
  smallGo(P_MSG);
}
static String threadName(uint8_t channel, const uint8_t* key) {
  if (channel) { ChannelDetails ch; return findChannel(key, ch) ? "#" + String(ch.name + (ch.name[0] == '#')) : String("Channel"); }
  ContactInfo* c = the_mesh.lookupContactByPubKey(key, 6);
  return c ? "@" + String(c->name) : String("Contact");
}

// ---------- messages ----------

static void writeTo(uint8_t channel, const uint8_t* k) {
  std::vector<uint8_t> key(k, k + 6);
  auto send = [channel, key](const String& s) {
    openThread(channel, key.data());
    if (!sendText(channel, key.data(), s.c_str())) smallBanner("Not sent", "Try again shortly");
  };
  static const char* quick[] = { "OK", "Yes", "No", "Hi!", "Thanks", "On my way", "Where are you?", "Call me" };
  std::vector<String> items = { "Write message" };
  for (auto q : quick) items.push_back(q);
  items.push_back("Cancel");
  openMenu("To " + threadName(channel, k).substring(1), items, [send, channel, key](int i) {
    if (i == 0) openKeys("Message", "", MAX_MSG, [send](const String& s) -> const char* {
      String t = s; t.trim();
      if (!t.length()) return "Write something";
      send(t); return NULL;
    });
    else if (i <= 8) send(quick[i - 1]);
  });
}
static void pickRecipient() {
  struct To { uint8_t channel; std::vector<uint8_t> key; };
  std::vector<String> items; std::vector<To> to;
  ChannelDetails ch;
  for (int i = 0; i < MAX_GROUP_CHANNELS; i++) if (the_mesh.getChannel(i, ch) && ch.name[0]) {
    to.push_back({ 1, std::vector<uint8_t>(ch.channel.secret, ch.channel.secret + 6) }); items.push_back(threadName(1, ch.channel.secret));
  }
  loadEntries();
  for (int i = 0; i < n_entries && i < MAX_ROWS; i++) if (entries[i].type == ADV_TYPE_CHAT || entries[i].type == ADV_TYPE_ROOM) {
    to.push_back({ 0, std::vector<uint8_t>(entries[i].key, entries[i].key + 6) }); items.push_back("@" + String(entries[i].name));
  }
  items.push_back("Cancel");
  openMenu("Send to", items, [to](int i) { if (i < (int)to.size()) writeTo(to[i].channel, to[i].key.data()); });
}
struct Chunk { String text; uint8_t kind; };   // 0 = theirs, 1 = mine, 2 = their heading, 3 = my heading
static void wrap(std::vector<Chunk>& out, String s, uint8_t kind) {
  s.replace("\n", " ");
  while (s.length()) {
    int n = 0, space = -1, w = 0;
    while (n < (int)s.length() && (w += ov.textWidth(s.substring(n, n + 1))) <= 122) { if (s[n] == ' ') space = n; n++; }
    if (n < (int)s.length() && space > 0) n = space;
    n = max(n, 1);
    out.push_back({ s.substring(0, n), kind });
    s = s.substring(n); s.trim();
  }
}
static void drawMessages() {
  if (!thread.set && store_.count()) { Msg& m = store_.at(store_.count() - 1); thread.set = true; thread.channel = m.channel; memcpy(thread.key, m.key, 6); }
  header(thread.set ? threadName(thread.channel, thread.key) : String("Messages"));
  std::vector<Chunk> c;
  if (thread.set) {
    int first = store_.count(), n = 0;
    while (first > 0 && n < 25) n += store_.at(--first).in(thread.channel, thread.key);
    for (int i = first; i < store_.count(); i++) {
      Msg& m = store_.at(i);
      if (!m.in(thread.channel, thread.key)) continue;
      char t[12]; timeText(m.ts, t, sizeof(t));
      String text = m.text, who;
      if (m.mine()) who = m.state == MSG_SENDING ? "sending" : m.state == MSG_DELIVERED ? "delivered" : m.state == MSG_FAILED ? "NOT SENT" : "sent";
      else if (m.channel) { int p = text.indexOf(": "); if (p > 0 && p < 32) { who = text.substring(0, p); text = text.substring(p + 2); } }
      else who = threadName(0, m.key).substring(1);
      who = fit(who, 80) + (t[0] ? " " + String(t) : String(""));
      if (who.length()) c.push_back({ who, (uint8_t)(m.mine() ? 3 : 2) });
      wrap(c, text, m.mine());
    }
    if (s_mode == M_PAGE && screen_on && store_.unread(thread.channel, thread.key)) store_.markRead(thread.channel, thread.key);
  }
  if (c.empty()) { put(64, 24, "No messages yet", top_center); put(64, 38, "Press to write", top_center); return; }
  const int H = 10, SHOW = 5;
  s_scroll = constrain(s_scroll, 0, max(0, (int)c.size() - SHOW));
  int first = max(0, (int)c.size() - SHOW - s_scroll);
  for (int i = 0; i < SHOW && first + i < (int)c.size(); i++) {
    Chunk& k = c[first + i]; int y = TOP + i * H, w = ov.textWidth(k.text), x = k.kind & 1 ? 123 - w : 1;
    put(x, k.kind >= 2 ? y - 1 : y, k.text);
    if (k.kind >= 2) ov.drawFastHLine(x, y + 8, w, 1);
  }
  if ((int)c.size() > SHOW) {   // scroll bar
    int h = max(6, 48 * SHOW / (int)c.size());
    ov.fillRect(126, 15 + (48 - h) * first / ((int)c.size() - SHOW), 2, h, 1);
  }
}

// ---------- settings ----------

static void askRestart() {
  if (need_restart) openMenu("Restart to apply?", { "Restart now", "Later" }, [](int i) { if (!i) { delay(100); ESP.restart(); } });
}
static void editSetting(int s) {
  int n = optionCount(s);
  if (n) {
    std::vector<String> items;
    for (int i = 0; i < n; i++) items.push_back(optionText(s, i));
    openMenu(setting_names[s], items, [s](int i) {
      if (s == S_CONN && i == optionNow(s)) return;
      if (!applyOption(s, i)) { smallBanner("Wi-Fi not set up", "Enter the network first"); return; }
      if (s == S_LIGHT && screens::oled_addr) oled.setBrightness(display.level);
      if (s == S_CONN) askRestart();
    }, optionNow(s));
    return;
  }
  String was = s == S_SSID ? prefs->wifi_ssid : s == S_NAME ? prefs->node_name : s == S_FREQ ? String(prefs->freq, 3) : String("");
  openKeys(setting_names[s], was, s == S_PASS ? 63 : s == S_SSID ? 32 : s == S_FREQ ? 8 : 24, [s](const String& v) -> const char* {
    const char* err = applyText(s, v.c_str());
    if (!err && s <= S_PASS) askRestart();
    return err;
  });
}
static void settingsMenu(const char* title, std::vector<int> which) {
  std::vector<String> items;
  for (int s : which) items.push_back(setting_names[s]);
  items.push_back("Back");
  openMenu(title, items, [which](int i) { if (i < (int)which.size()) editSetting(which[i]); });
}

// ---------- pages ----------

static int channelAt(int n, ChannelDetails& ch) {   // n-th used channel; -1 = count them
  int k = 0;
  for (int i = 0; i < MAX_GROUP_CHANNELS; i++) if (the_mesh.getChannel(i, ch) && ch.name[0]) { if (k == n) return i; k++; }
  return n < 0 ? k : -1;
}
static void drawPage() {
  bool con = ui->hasConnection(), online = WiFi.status() == WL_CONNECTED;
  if (s_page == P_MSG) return drawMessages();
  header(s_page == P_HOME ? "MeshCore" : page_names[s_page]);
  switch (s_page) {
    case P_HOME: {
      uint32_t m = millis() / 60000;
      put(64, TOP + 1, fit(prefs->node_name, 126), top_center);
      row(1, "Contacts: " + String(the_mesh.getNumContacts()), "New: " + String(unreadAll()));
      row(2, conn == CONN_OFF ? "Phone link off" : con ? "Phone connected" : conn == CONN_WIFI ? (online ? WiFi.localIP().toString() : String("Wi-Fi connecting")) : "Phone PIN: " + String(ble_pin));
      row(3, "Up: " + (m >= 1440 ? String(m / 1440) + "d " : String("")) + String(m / 60 % 24) + "h " + String(m % 60) + "m", String(prefs->freq, 2) + " MHz");
      break;
    }
    case P_CONTACTS:
      loadEntries();
      list(P_CONTACTS, n_entries, [](int i, String& l, String& r) {
        Entry& e = entries[i];
        l = (e.unread ? "* " : "") + String(e.name);
        r = e.type == ADV_TYPE_REPEATER ? "Rptr" : e.type == ADV_TYPE_ROOM ? "Room" : e.type == ADV_TYPE_SENSOR ? "Sensor"
            : !e.known_path ? "" : e.hops ? String(e.hops) + (e.hops == 1 ? " hop" : " hops") : String("direct");
      }, "No contacts yet", "Announce from Home");
      break;
    case P_CHANNELS: {
      ChannelDetails c;
      list(P_CHANNELS, channelAt(-1, c), [](int i, String& l, String& r) {
        ChannelDetails ch; if (channelAt(i, ch) < 0) return;
        int n = store_.unread(1, ch.channel.secret);
        l = threadName(1, ch.channel.secret); if (n) r = String(n) + " new";
      }, "No channels", "Add one in the app");
      break;
    }
    case P_LORA:
      row(0, "Freq:", String(prefs->freq, 3) + " MHz");
      row(1, "BW " + String(prefs->bw, prefs->bw < 100 ? 1 : 0) + "  SF" + String(prefs->sf) + "  CR 4/" + String(prefs->cr));
      row(2, "Power:", String(prefs->tx_power_dbm) + " dBm");
      row(3, "Last signal:", radio_driver.getPacketsRecv() ? String((int)radio_driver.getLastRSSI()) + " / " + String(radio_driver.getLastSNR(), 0) : String("none yet"));
      break;
    case P_PHONE:
      row(0, conn == CONN_WIFI ? "Wi-Fi" : conn == CONN_OFF ? "Connection off" : "Bluetooth", conn == CONN_OFF ? "" : con ? "connected" : "waiting");
      if (conn == CONN_WIFI) { row(1, "Net:", fit(prefs->wifi_ssid, 90)); row(2, "IP:", online ? WiFi.localIP().toString() : String("connecting")); row(3, "Port:", String(TCP_PORT)); }
      else if (conn == CONN_BLUETOOTH && con) { row(1, "Your phone is linked"); row(2, "PIN:", String(ble_pin)); }
      else if (conn == CONN_BLUETOOTH) {
        ov.setFont(&fonts::FreeSansBold9pt7b); put(64, 30, "PIN " + String(ble_pin), top_center); ov.setFont(&arial10);
        row(3, need_restart ? "Restart to apply" : "Enter it in the app");
      }
      break;
    case P_SETTINGS:
      list(P_SETTINGS, S_COUNT, [](int i, String& l, String& r) {
        static const char* brief[S_COUNT] = { "Phone link", "Wi-Fi net", "Wi-Fi pass", "Name", "Frequency", "Bandwidth", "Spreading", "Coding rate", "Power", "Time zone", "Screen off", "Brightness" };
        l = brief[i]; r = fit(settingValue(i), 60);
      }, "", "");
      break;
  }
}
static void drawNav() {
  const int w = P_COUNT * 8 + (P_COUNT - 1) * 4, x = (128 - w) / 2, y = 55;
  ov.fillRect(x - 4, y - 4, w + 8, 13, 0);
  ov.drawRect(x - 3, y - 3, w + 6, 12, 1);
  for (int i = 0; i < P_COUNT; i++) {
    if (i == s_page) ov.fillRect(x + i * 12 - 2, y - 2, 12, 11, 1);
    ov.drawBitmap(x + i * 12, y - 1, page_icons[i], 8, 8, i == s_page ? 0 : 1);
  }
}
static void popup(int w, int h, int& x, int& y) {
  x = (128 - w) / 2; y = (64 - h) / 2;
  ov.fillRect(x - 2, y - 2, w + 4, h + 4, 0);
  ov.drawRoundRect(x, y, w, h, 3, 1);
}
static void drawMenu() {
  int n = menu.items.size(), show = min(n, 4), w = ov.textWidth(menu.title) + 14, x, y;
  for (auto& s : menu.items) w = max(w, (int)ov.textWidth(s) + 30);
  w = min(w, 126);
  popup(w, 15 + show * 11, x, y);
  put(64, y + 2, fit(menu.title, w - 8), top_center);
  ov.drawFastHLine(x + 3, y + 12, w - 6, 1);
  int first = constrain(menu.sel - 1, 0, max(0, n - show));
  for (int i = 0; i < show; i++) {
    String s = fit(menu.items[first + i], w - 28);
    put(64, y + 14 + i * 11, first + i == menu.sel ? "> " + s + " <" : s, top_center);
  }
  if (n > show) ov.fillRect(x + w - 4, y + 14 + (show * 11 - 8) * first / max(1, n - show), 2, 7, 1);
}

// ---------- on-screen keyboard ----------

static const char* key_rows[3][4] = {
  { "1234567890", "qwertyuiop", "asdfghjkl'", "zxcvbnm,.?" },
  { "1234567890", "QWERTYUIOP", "ASDFGHJKL'", "ZXCVBNM,.?" },
  { "1234567890", "!@#$%^&*()", "-_=+[]{};:", "\"\\/|<>~`,." },
};
static const char* key_bottom[5] = { "abc", "space", "del", "exit", "OK" };
static void drawKeys() {
  String t = keys.text.length() ? keys.text : String("");
  ov.drawRoundRect(0, 0, 128, 13, 2, 1);
  if (keys.err.length()) put(4, 2, fit(keys.err, 120));
  else if (!t.length()) { put(4, 2, fit(keys.title + "...", 120)); }
  else {
    while (ov.textWidth(t) > 116) t.remove(0, 1);
    put(4, 2, t);
  }
  if (millis() / 500 % 2) ov.drawFastVLine(5 + (keys.err.length() ? 0 : (int)ov.textWidth(t)), 2, 9, 1);
  ov.setFont(&fonts::Font0);
  for (int r = 0; r < 5; r++) for (int c = 0; c < (r < 4 ? 10 : 5); c++) {
    bool on = r == keys.row && c == (r < 4 ? keys.col : keys.col / 2);
    int w = r < 4 ? 12 : 25, x = 2 + c * (r < 4 ? 125 : 250) / 10, y = 14 + r * 10;
    if (on) ov.fillRoundRect(x, y, w, 10, 1, 1);
    ov.setTextColor(on ? 0 : 1);
    String s = r < 4 ? String(key_rows[keys.layer][r][c]) : c == 0 ? String(keys.layer == 0 ? "ABC" : keys.layer == 1 ? "#+=" : "abc") : String(key_bottom[c]);
    if (s == "space") s = "____";
    put(x + w / 2 + 1, y + 1, s, top_center);
  }
  ov.setTextColor(1);
  ov.setFont(&arial10);
}
static void pressKey() {
  keys.err = "";
  if (keys.row < 4) { if ((int)keys.text.length() < keys.max) keys.text += key_rows[keys.layer][keys.row][keys.col]; return; }
  switch (keys.col / 2) {
    case 0: keys.layer = (keys.layer + 1) % 3; break;
    case 1: if ((int)keys.text.length() < keys.max) keys.text += ' '; break;
    case 2: if (keys.text.length()) keys.text.remove(keys.text.length() - 1); break;
    case 3: s_mode = M_PAGE; break;
    case 4: {
      auto done = keys.done;
      s_mode = M_PAGE;
      const char* err = done(keys.text);
      if (err) { keys.err = err; s_mode = M_KEYS; }
    }
  }
}

// ---------- drawing and input ----------

static void drawSmall() {
  ov.fillScreen(0); ov.setFont(&arial10); ov.setTextColor(1); ov.setTextWrap(false);
  if (s_mode == M_KEYS) drawKeys();
  else {
    drawPage();
    if (s_mode == M_PAGE && s_nav_at && millis() - s_nav_at < 2000) drawNav();
    if (s_mode == M_MENU) drawMenu();
  }
  if ((int32_t)(banner.until - millis()) > 0 && s_mode != M_KEYS) {
    int x, y, w = constrain(max(ov.textWidth(banner.top), ov.textWidth(banner.text)) + 14, 70, 126);
    popup(w, 32, x, y);
    put(64, y + 5, fit(banner.top, w - 8), top_center);
    put(64, y + 18, fit(banner.text, w - 8), top_center);
  }
  if (screens::oled_addr) ov.pushSprite(0, 0);
}
static void pageMenu() {
  switch (s_page) {
    case P_HOME:
      openMenu("Home", { "Back", "New message", "Announce nearby", "Announce to all", "Screen off" }, [](int i) {
        if (i == 1) pickRecipient();
        if (i == 2 || i == 3) smallBanner(ui->announce(i == 3) ? "Announced" : "Not sent", i == 3 ? "To the whole mesh" : "To radios nearby");
        if (i == 4) { screen_on = false; if (screens::oled_addr) oled.sleep(); }
      });
      break;
    case P_MSG: {
      if (!thread.set) { pickRecipient(); break; }
      openMenu("Messages", { "Back", "Reply", "New message", "Conversations", "Resend failed", "Delete chat" }, [](int i) {
        if (i == 1) writeTo(thread.channel, thread.key);
        if (i == 2) pickRecipient();
        if (i == 3) {
          std::vector<String> items; std::vector<Msg*> first;
          for (int k = store_.count() - 1; k >= 0 && items.size() < 20; k--) {
            Msg& m = store_.at(k); bool seen = false;
            for (Msg* f : first) seen |= f->in(m.channel, m.key);
            if (!seen) { first.push_back(&m); items.push_back(threadName(m.channel, m.key)); }
          }
          std::vector<std::vector<uint8_t>> ks; std::vector<uint8_t> chs;
          for (Msg* f : first) { ks.emplace_back(f->key, f->key + 6); chs.push_back(f->channel); }
          items.push_back("Back");
          openMenu("Conversations", items, [ks, chs](int n) { if (n < (int)ks.size()) openThread(chs[n], ks[n].data()); });
        }
        if (i == 4) {
          uint32_t id = 0;
          for (int k = 0; k < store_.count(); k++) if (store_.at(k).in(thread.channel, thread.key) && store_.at(k).state == MSG_FAILED) id = store_.at(k).id;
          if (!id) smallBanner("Nothing to resend", "No failed messages");
          else if (!resend(id)) smallBanner("Not sent", "Try again shortly");
        }
        if (i == 5) openMenu("Delete this chat?", { "No", "Yes, delete" }, [](int n) {
          if (n) { store_.remove(thread.channel, thread.key); thread.set = false; }
        });
      }, 1);
      break;
    }
    case P_CONTACTS: {
      loadEntries();
      if (!n_entries) { openMenu("Contacts", { "Back", "Announce nearby", "Announce to all" }, [](int i) { if (i) smallBanner(ui->announce(i == 2) ? "Announced" : "Not sent", i == 2 ? "To the whole mesh" : "To radios nearby"); }); break; }
      Entry e = entries[constrain(s_sel[P_CONTACTS], 0, n_entries - 1)];
      if (e.type != ADV_TYPE_CHAT && e.type != ADV_TYPE_ROOM) { smallBanner(e.name, "Can't receive messages"); break; }
      openMenu(e.name, { "Write message", "Open chat", "Back" }, [e](int i) { if (i == 0) writeTo(0, e.key); if (i == 1) openThread(0, e.key); });
      break;
    }
    case P_CHANNELS: {
      ChannelDetails ch;
      if (channelAt(s_sel[P_CHANNELS], ch) < 0) break;
      std::vector<uint8_t> k(ch.channel.secret, ch.channel.secret + 6);
      openMenu(threadName(1, k.data()), { "Write message", "Open chat", "Back" }, [k](int i) { if (i == 0) writeTo(1, k.data()); if (i == 1) openThread(1, k.data()); });
      break;
    }
    case P_LORA: settingsMenu("Radio", { S_FREQ, S_BW, S_SF, S_CR, S_POWER }); break;
    case P_PHONE: settingsMenu("Phone", { S_CONN, S_SSID, S_PASS }); break;
    case P_SETTINGS: editSetting(s_sel[P_SETTINGS]); break;
  }
}
static void joySmall(joy::Key k) {
  bool was_on = screen_on;
  wake(); dirty = true;
  if (!was_on) return;   // the press that wakes the screen does nothing else
  if ((int32_t)(banner.until - millis()) > 0 && s_mode != M_KEYS) {
    banner.until = millis();
    if (k == joy::OK && banner.message && s_mode == M_PAGE) openThread(banner.channel, banner.key);
    if (k == joy::OK) return;
  }
  if (s_mode == M_KEYS) {
    if (k == joy::UP) keys.row = (keys.row + 4) % 5;
    if (k == joy::DOWN) keys.row = (keys.row + 1) % 5;
    int step = keys.row < 4 ? 1 : 2;
    if (k == joy::LEFT) keys.col = (keys.col + 10 - step) % 10;
    if (k == joy::RIGHT) keys.col = (keys.col + step) % 10;
    if (k == joy::OK) pressKey();
  } else if (s_mode == M_MENU) {
    int n = menu.items.size();
    if (k == joy::UP) menu.sel = (menu.sel + n - 1) % n;
    if (k == joy::DOWN) menu.sel = (menu.sel + 1) % n;
    if (k == joy::LEFT) s_mode = M_PAGE;
    if (k == joy::OK) { auto done = menu.done; int i = menu.sel; s_mode = M_PAGE; done(i); }   // may open the next menu
  } else {
    int d = k == joy::UP ? -1 : k == joy::DOWN ? 1 : 0;
    if (k == joy::LEFT) smallGo(s_page - 1);
    if (k == joy::RIGHT) smallGo(s_page + 1);
    if (d && s_page == P_MSG) s_scroll -= d * 2;
    else if (d) s_sel[s_page] = max(0, s_sel[s_page] + d);
    if (d) s_nav_at = 0;
    if (k == joy::OK) { s_nav_at = 0; pageMenu(); }
  }
}
static void loopSmall() {
  static uint32_t drawn = 0;
  int e = user_btn.check();
  if (e == BUTTON_EVENT_CLICK) joySmall(s_mode == M_MENU ? joy::DOWN : joy::RIGHT);
  else if (e == BUTTON_EVENT_LONG_PRESS) joySmall(joy::OK);
  joy::Key k = joy::read();
  if (k != joy::NONE) joySmall(k);
  if (screen_on && screenOffMs() && millis() - small_seen > screenOffMs()) { screen_on = false; if (screens::oled_addr) oled.sleep(); }
  if (screen_on && (dirty || millis() - drawn > 500)) { dirty = false; drawn = millis(); drawSmall(); }
}
