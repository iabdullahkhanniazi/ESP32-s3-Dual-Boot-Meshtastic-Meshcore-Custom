// ARS-AKN touch interface for MeshCore: home, contacts, channels and chats.
#include "../../examples/companion_radio/MyMesh.h"
#include <SPIFFS.h>
#include <WiFi.h>
#include <esp_mac.h>
unsigned int decode_base64(const unsigned char* input, unsigned int len, unsigned char* output);   // defined in BaseChatMesh.cpp
#include <lvgl.h>
#include <target.h>
#include "MessageStore.h"
#define OLED_DRAW
#include "FindScreen.h"
#include "Joystick.h"

static Oled oled;
static LGFX_Sprite ov(&oled);
static bool small = false;      // using the OLED instead of the touch LCD
static uint32_t small_seen;     // last time something happened on it

#define C(x) lv_color_hex(x)
static const uint32_t BG = 0x0A0D12, CARD = 0x171C24, CARD_ON = 0x202833, INK = 0xF4F7FA, MUTED = 0x8B97A6,
                      ACCENT = 0xFF7A45, BLUE = 0x4DA3FF, GREEN = 0x3DDC84, RED = 0xFF5C5C;
static const int BAR = 28, NAV = 44, MAX_ROWS = 60, SHOWN_MSGS = 40, INPUT_H = 40, KEYS_H = 126, MAX_MSG = 140;

static UITask* ui;
static MessageStore store_;
static NodePrefs* prefs;
static uint32_t ble_pin;
static int conn;   // ConnMode this run started with
static lv_obj_t *main_scr, *chat_scr, *pages[5], *nav_btn[5], *nav_badge[5], *clock_lbl, *bt_lbl;
static lv_obj_t *home_name, *home_radio, *home_bt, *home_count;
static lv_obj_t *chat_title, *chat_sub, *chat_list, *chat_bar, *chat_input, *chat_keys;
static lv_obj_t *dialog, *dlg_name, *dlg_key, *dlg_keys, *dlg_err;
static bool dirty = true, screen_on = true, swallow = false;
static uint32_t toast_until;
static lv_obj_t* toast_box;

// the open conversation
static struct { bool open; uint8_t channel, key[6]; char name[32]; } chat;

// direct messages waiting for a delivery receipt
struct Pending { uint32_t id, ts, due, acks[3]; uint8_t tries; bool used; };
static Pending pending[4];

// ---------- mesh actions ----------

bool UITask::sendDirect(ContactInfo& to, uint32_t ts, uint8_t attempt, const char* text, uint32_t& ack, uint32_t& timeout) {
  if (the_mesh.sendMessage(to, ts, attempt, text, ack, timeout) == MSG_SEND_FAILED) return false;
  auto& e = the_mesh.expected_ack_table[the_mesh.next_ack_idx];
  e.msg_sent = millis(); e.ack = ack; e.contact = &to;
  the_mesh.next_ack_idx = (the_mesh.next_ack_idx + 1) % EXPECTED_ACK_TABLE_SIZE;
  return true;
}
bool UITask::sendChannel(ChannelDetails& ch, uint32_t ts, const char* text) {
  return the_mesh.sendGroupMessage(ts, ch.channel, prefs->node_name, text, strlen(text));
}
bool UITask::announce(bool whole_mesh) {
  mesh::Packet* p = prefs->advert_loc_policy == ADVERT_LOC_NONE ? the_mesh.createSelfAdvert(prefs->node_name)
                    : the_mesh.createSelfAdvert(prefs->node_name, sensors.node_lat, sensors.node_lon);
  if (!p) return false;
  if (whole_mesh) {
    TransportKey scope;
    memcpy(&scope.key, prefs->default_scope_key, sizeof(scope.key));
    the_mesh.sendFloodScoped(scope, p, 0);
  } else the_mesh.sendZeroHop(p);
  return true;
}
void UITask::saveChannels() { the_mesh.saveChannels(); }

static uint32_t now() { return the_mesh.getRTCClock()->getCurrentTime(); }

static bool findChannel(const uint8_t* key, ChannelDetails& ch, int* idx = NULL) {
  for (int i = 0; i < MAX_GROUP_CHANNELS; i++)
    if (the_mesh.getChannel(i, ch) && ch.name[0] && !memcmp(ch.channel.secret, key, 6)) { if (idx) *idx = i; return true; }
  return false;
}

static bool transmit(Pending& p, const Msg& m) {
  ContactInfo* to = the_mesh.lookupContactByPubKey(m.key, 6);
  if (!to) return false;
  if (p.tries == 2) the_mesh.resetPathTo(*to);   // last try: search for a new route
  uint32_t timeout = 0;
  if (!ui->sendDirect(*to, p.ts, p.tries, m.text, p.acks[p.tries], timeout)) return false;
  p.tries++;
  p.due = millis() + timeout + 1500;
  return true;
}

static bool sendDirectMsg(uint32_t id) {
  Msg* m = store_.byId(id);
  for (auto& p : pending) if (!p.used && m) {
    p = {}; p.id = id; p.ts = m->ts;
    return p.used = transmit(p, *m);
  }
  return false;
}

static void checkPending() {
  for (auto& p : pending) if (p.used && (int32_t)(millis() - p.due) > 0) {
    Msg* m = store_.byId(p.id);
    if (m && p.tries < 3 && transmit(p, *m)) continue;
    p.used = false;
    store_.setState(p.id, MSG_FAILED);
    dirty = true;
  }
}

// ---------- small helpers ----------

static lv_obj_t* box(lv_obj_t* parent, int w, int h, uint32_t color, int radius = 0) {
  lv_obj_t* o = lv_obj_create(parent);
  lv_obj_remove_style_all(o);
  lv_obj_set_size(o, w, h);
  lv_obj_set_style_bg_color(o, C(color), 0);
  lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(o, radius, 0);
  lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  return o;
}
static lv_obj_t* label(lv_obj_t* parent, const char* text, uint32_t color = INK, const lv_font_t* font = &lv_font_montserrat_14) {
  lv_obj_t* l = lv_label_create(parent);
  lv_label_set_text(l, text);
  lv_obj_set_style_text_color(l, C(color), 0);
  lv_obj_set_style_text_font(l, font, 0);
  return l;
}
static lv_obj_t* oneLine(lv_obj_t* l, int w) {
  lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
  lv_obj_set_size(l, w, lv_font_get_line_height(lv_obj_get_style_text_font(l, 0)));
  return l;
}
static lv_obj_t* button(lv_obj_t* parent, const char* text, int w, int h, uint32_t color, uint32_t ink, lv_event_cb_t cb, void* data = NULL) {
  lv_obj_t* b = box(parent, w, h, color, 8);
  lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_bg_opa(b, LV_OPA_60, LV_STATE_PRESSED);
  lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, data);
  lv_obj_center(label(b, text, ink));
  return b;
}
static lv_obj_t* input(lv_obj_t* parent, int w, const char* hint, int max) {
  lv_obj_t* t = lv_textarea_create(parent);
  lv_textarea_set_one_line(t, true);
  lv_textarea_set_max_length(t, max);
  lv_textarea_set_placeholder_text(t, hint);
  lv_obj_set_size(t, w, 34);
  lv_obj_set_style_bg_color(t, C(CARD), 0);
  lv_obj_set_style_border_color(t, C(CARD_ON), 0);
  lv_obj_set_style_border_color(t, C(BLUE), LV_STATE_FOCUSED);
  lv_obj_set_style_border_width(t, 1, 0);
  lv_obj_set_style_radius(t, 8, 0);
  lv_obj_set_style_pad_all(t, 7, 0);
  lv_obj_set_style_text_color(t, C(INK), 0);
  return t;
}
static lv_obj_t* keyboard(lv_obj_t* parent, lv_obj_t* target, lv_event_cb_t cb) {
  lv_obj_t* k = lv_keyboard_create(parent);
  lv_obj_set_size(k, 320, KEYS_H);
  lv_obj_align(k, LV_ALIGN_BOTTOM_MID, 0, 0);
  lv_obj_set_style_bg_color(k, C(BG), 0);
  lv_obj_set_style_pad_all(k, 3, 0);
  lv_obj_set_style_pad_gap(k, 3, 0);
  lv_obj_set_style_bg_color(k, C(CARD_ON), LV_PART_ITEMS);
  lv_obj_set_style_text_color(k, C(INK), LV_PART_ITEMS);
  lv_obj_set_style_bg_color(k, C(BLUE), LV_PART_ITEMS | LV_STATE_PRESSED);
  lv_obj_set_style_shadow_width(k, 0, LV_PART_ITEMS);
  lv_obj_set_style_radius(k, 5, LV_PART_ITEMS);
  lv_keyboard_set_textarea(k, target);
  lv_obj_add_event_cb(k, cb, LV_EVENT_READY, NULL);
  lv_obj_add_event_cb(k, cb, LV_EVENT_CANCEL, NULL);
  return k;
}
static void show(lv_obj_t* o, bool on) { on ? lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN) : lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN); }

static void setBadge(lv_obj_t* b, int n) {
  show(b, n > 0);
  lv_label_set_text_fmt(lv_obj_get_child(b, 0), n > 99 ? "99+" : "%d", n);
}
static lv_obj_t* badge(lv_obj_t* parent, int n) {
  lv_obj_t* b = box(parent, LV_SIZE_CONTENT, 18, ACCENT, 9);
  lv_obj_set_style_min_width(b, 18, 0);
  lv_obj_set_style_pad_hor(b, 5, 0);
  lv_obj_center(label(b, "", BG, &lv_font_montserrat_12));
  setBadge(b, n);
  return b;
}
static uint32_t start_clock;   // what the clock would have read at power on if nobody had set it
RTC_NOINIT_ATTR static uint32_t clock_ok;   // survives a restart, as the clock itself does
static bool clockSet() {
  if (clock_ok != 0xC10C0C10 && (int32_t)(now() - start_clock) > (int32_t)(millis() / 1000 + 5)) clock_ok = 0xC10C0C10;
  return clock_ok == 0xC10C0C10;
}
static void timeText(uint32_t ts, char* out, int len) {
  if (!clockSet() || ts < 1767225600) { out[0] = 0; return; }
  int32_t off = prefs->tz_offset * 3600;
  time_t t = ts + off, n = now() + off;
  struct tm a, b; gmtime_r(&t, &a); gmtime_r(&n, &b);
  strftime(out, len, a.tm_yday == b.tm_yday && a.tm_year == b.tm_year ? "%H:%M" : "%d %b", &a);
}
static uint32_t screenOffMs() { return prefs->ui_auto_off_delay && prefs->ui_auto_off_delay < 30 ? 60000 : prefs->ui_auto_off_delay * 1000; }
static void wake() {
  if (small) { small_seen = millis(); if (!screen_on) { screen_on = true; if (screens::oled_addr) oled.wakeup(); } return; }
  lv_display_trigger_activity(NULL);
  if (!screen_on) { screen_on = true; display.light(true); }
}
static void toast(const char* text, uint32_t color = BLUE) {
  if (small) return;
  if (toast_box) lv_obj_delete(toast_box);
  toast_box = box(lv_layer_top(), 300, 34, CARD_ON, 8);
  lv_obj_align(toast_box, LV_ALIGN_TOP_MID, 0, 32);
  lv_obj_set_style_border_width(toast_box, 1, 0);
  lv_obj_set_style_border_color(toast_box, C(color), 0);
  lv_obj_align(oneLine(label(toast_box, text), 280), LV_ALIGN_LEFT_MID, 10, 0);
  toast_until = millis() + 3500;
}

// ---------- chat screen ----------

static void fillChat();

static void showKeys(bool on) {
  show(chat_keys, on);
  int bottom = on ? KEYS_H : 0;
  lv_obj_align(chat_bar, LV_ALIGN_BOTTOM_MID, 0, -bottom);
  lv_obj_set_height(chat_list, 240 - 34 - INPUT_H - bottom);
  lv_obj_update_layout(chat_list);
  lv_obj_scroll_to_y(chat_list, LV_COORD_MAX, LV_ANIM_OFF);
  if (!on) lv_obj_remove_state(chat_input, LV_STATE_FOCUSED);
}

static bool sendText(uint8_t channel, const uint8_t* key, const char* s) {
  uint32_t ts = the_mesh.getRTCClock()->getCurrentTimeUnique();
  bool ok;
  if (channel) {
    ChannelDetails ch;
    ok = findChannel(key, ch) && ui->sendChannel(ch, ts, s);
    store_.add(1, key, ts, ok ? MSG_SENT : MSG_FAILED, s);
  } else {
    uint32_t id = store_.add(0, key, ts, MSG_SENDING, s);
    ok = sendDirectMsg(id);
    if (!ok) store_.setState(id, MSG_FAILED);
  }
  dirty = true;
  return ok;
}
static void sendNow() {
  String s = lv_textarea_get_text(chat_input);
  s.trim();
  if (!s.length()) return;
  if (!sendText(chat.channel, chat.key, s.c_str())) toast("Could not send, try again shortly", RED);
  lv_textarea_set_text(chat_input, "");
  fillChat();
}

static bool resend(uint32_t id) {
  Msg* m = store_.byId(id);
  if (!m || m->state != MSG_FAILED) return true;
  m->ts = the_mesh.getRTCClock()->getCurrentTimeUnique();
  bool ok;
  if (m->channel) {
    ChannelDetails ch;
    ok = findChannel(m->key, ch) && ui->sendChannel(ch, m->ts, m->text);
    if (ok) store_.setState(id, MSG_SENT);
  } else {
    ok = sendDirectMsg(id);
    if (ok) store_.setState(id, MSG_SENDING);
  }
  dirty = true;
  return ok;
}
static void onRetry(lv_event_t* e) {
  if (!resend((uint32_t)(uintptr_t)lv_event_get_user_data(e))) toast("Could not send, try again shortly", RED);
}

static void fillChat() {
  lv_obj_clean(chat_list);
  int first = store_.count(), n = 0;
  while (first > 0 && n < SHOWN_MSGS) if (store_.at(--first).in(chat.channel, chat.key)) n++;
  if (!n) {
    lv_obj_t* l = label(chat_list, chat.channel ? "No messages yet.\nEveryone with this channel can read what you send." : "No messages yet.", MUTED);
    lv_obj_set_width(l, 290);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  }
  for (int i = first; i < store_.count(); i++) {
    Msg& m = store_.at(i);
    if (!m.in(chat.channel, chat.key)) continue;
    bool mine = m.mine();
    lv_obj_t* row = box(chat_list, 304, LV_SIZE_CONTENT, BG);
    lv_obj_t* b = box(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT, mine ? 0x1F4E80 : CARD_ON, 10);
    lv_obj_set_style_max_width(b, 240, 0);
    lv_obj_set_style_pad_hor(b, 9, 0);
    lv_obj_set_style_pad_ver(b, 6, 0);
    lv_obj_set_style_pad_row(b, 2, 0);
    lv_obj_set_flex_flow(b, LV_FLEX_FLOW_COLUMN);
    lv_obj_align(b, mine ? LV_ALIGN_TOP_RIGHT : LV_ALIGN_TOP_LEFT, 0, 0);
    const char* text = m.text;
    const char* colon = !mine && m.channel ? strstr(m.text, ": ") : NULL;
    if (colon) {
      char who[33];
      strlcpy(who, m.text, min((int)sizeof(who), (int)(colon - m.text) + 1));
      label(b, who, ACCENT, &lv_font_montserrat_12);
      text = colon + 2;
    }
    lv_obj_t* t = label(b, text);
    lv_obj_set_style_max_width(t, 222, 0);
    char when[12], foot[60];
    timeText(m.ts, when, sizeof(when));
    const char* st = m.state == MSG_SENDING ? "Sending" : m.state == MSG_SENT ? "Sent" : m.state == MSG_DELIVERED ? LV_SYMBOL_OK " Delivered"
                     : m.state == MSG_FAILED ? LV_SYMBOL_REFRESH " Not delivered, tap to retry" : "";
    snprintf(foot, sizeof(foot), "%s%s%s", when, when[0] && st[0] ? "  " : "", st);
    if (foot[0]) label(b, foot, m.state == MSG_FAILED ? 0xFFB0B0 : m.state == MSG_DELIVERED ? GREEN : 0xA9B6C6, &lv_font_montserrat_12);
    if (m.state == MSG_FAILED) {
      lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
      lv_obj_add_event_cb(b, onRetry, LV_EVENT_CLICKED, (void*)(uintptr_t)m.id);
    }
  }
  lv_obj_update_layout(chat_list);
  lv_obj_scroll_to_y(chat_list, LV_COORD_MAX, LV_ANIM_OFF);
}

static void openChat(uint8_t channel, const uint8_t* key, const char* name, const char* sub) {
  chat.open = true; chat.channel = channel;
  memcpy(chat.key, key, 6);
  strlcpy(chat.name, name, sizeof(chat.name));
  lv_label_set_text(chat_title, name);
  lv_label_set_text(chat_sub, sub);
  lv_textarea_set_text(chat_input, "");
  store_.markRead(channel, key);
  lv_screen_load(chat_scr);
  showKeys(false);
  fillChat();
}
static void closeChat(lv_event_t*) { chat.open = false; showKeys(false); lv_screen_load(main_scr); dirty = true; }

static void buildChat() {
  chat_scr = lv_obj_create(NULL);
  lv_obj_set_style_bg_color(chat_scr, C(BG), 0);
  lv_obj_remove_flag(chat_scr, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_t* head = box(chat_scr, 320, 34, CARD);
  button(head, LV_SYMBOL_LEFT, 46, 34, CARD, INK, closeChat);
  chat_title = oneLine(label(head, "", INK, &lv_font_montserrat_16), 170);
  lv_obj_align(chat_title, LV_ALIGN_LEFT_MID, 48, 0);
  chat_sub = label(head, "", MUTED, &lv_font_montserrat_12);
  lv_obj_align(chat_sub, LV_ALIGN_RIGHT_MID, -8, 0);

  chat_list = box(chat_scr, 320, 240 - 34 - INPUT_H, BG);
  lv_obj_set_pos(chat_list, 0, 34);
  lv_obj_add_flag(chat_list, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(chat_list, LV_DIR_VER);
  lv_obj_set_style_pad_all(chat_list, 8, 0);
  lv_obj_set_style_pad_row(chat_list, 6, 0);
  lv_obj_set_flex_flow(chat_list, LV_FLEX_FLOW_COLUMN);
  lv_obj_add_flag(chat_list, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(chat_list, [](lv_event_t*) { showKeys(false); }, LV_EVENT_CLICKED, NULL);

  chat_bar = box(chat_scr, 320, INPUT_H, BG);
  chat_input = input(chat_bar, 262, "Message", MAX_MSG);
  lv_obj_align(chat_input, LV_ALIGN_LEFT_MID, 4, 0);
  lv_obj_add_event_cb(chat_input, [](lv_event_t*) { showKeys(true); }, LV_EVENT_CLICKED, NULL);
  lv_obj_align(button(chat_bar, LV_SYMBOL_RIGHT, 46, 34, BLUE, BG, [](lv_event_t*) { sendNow(); }), LV_ALIGN_RIGHT_MID, -4, 0);
  chat_keys = keyboard(chat_scr, chat_input, [](lv_event_t* e) {
    if (lv_event_get_code(e) == LV_EVENT_READY) sendNow();
    else showKeys(false);
  });
  showKeys(false);
}

// ---------- contacts and channels ----------

static lv_obj_t* listRow(lv_obj_t* page, const char* icon, uint32_t color, const char* name, const char* sub, const char* when, int unread) {
  lv_obj_t* r = box(page, 308, 46, CARD, 8);
  lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_bg_color(r, C(CARD_ON), LV_STATE_PRESSED);
  lv_obj_t* i = box(r, 32, 32, CARD_ON, 16);
  lv_obj_align(i, LV_ALIGN_LEFT_MID, 7, 0);
  lv_obj_center(label(i, icon, color));
  lv_obj_set_pos(oneLine(label(r, name), 190), 47, 5);
  lv_obj_set_pos(oneLine(label(r, sub, MUTED, &lv_font_montserrat_12), 205), 47, 25);
  lv_obj_align(label(r, when, MUTED, &lv_font_montserrat_12), LV_ALIGN_TOP_RIGHT, -8, 7);
  if (unread) lv_obj_align(badge(r, unread), LV_ALIGN_BOTTOM_RIGHT, -8, -5);
  return r;
}

struct Entry { uint8_t key[6]; char name[32]; uint8_t type; uint32_t when; int unread; bool known_path; uint8_t hops; };
static Entry* entries;
static int n_entries;

static void onContact(lv_event_t* e) {
  Entry& c = entries[(int)(intptr_t)lv_event_get_user_data(e)];
  if (c.type != ADV_TYPE_CHAT && c.type != ADV_TYPE_ROOM) {
    toast(c.type == ADV_TYPE_REPEATER ? "Repeater: it only passes messages on" : "This device does not take messages");
    return;
  }
  char sub[24];
  if (!c.known_path) strcpy(sub, "Route unknown");
  else if (c.hops == 0) strcpy(sub, "Direct");
  else snprintf(sub, sizeof(sub), "%d hop%s", c.hops, c.hops > 1 ? "s" : "");
  openChat(0, c.key, c.name, sub);
}

static void loadEntries() {
  n_entries = 0;
  ContactInfo c;
  auto it = the_mesh.startContactsIterator();
  while (n_entries < MAX_CONTACTS && it.hasNext(&the_mesh, c)) {
    if (c.type == ADV_TYPE_NONE) continue;
    Entry& e = entries[n_entries++];
    memcpy(e.key, c.id.pub_key, 6);
    strlcpy(e.name, c.name, sizeof(e.name));
    e.type = c.type;
    Msg* m = store_.last(0, e.key);
    e.when = m && m->ts > c.lastmod ? m->ts : c.lastmod;
    e.unread = store_.unread(0, e.key);
    e.known_path = c.out_path_len != OUT_PATH_UNKNOWN;
    e.hops = c.out_path_len & 63;
  }
#ifdef UI_TEST
  for (const char* n : { "Test contact", "A much longer contact name", "Hill repeater" }) { Entry& e = entries[n_entries++]; e = {}; strlcpy(e.name, n, sizeof(e.name)); e.type = n[0] == 'H' ? ADV_TYPE_REPEATER : ADV_TYPE_CHAT; e.known_path = true; e.hops = n[0] == 'T' ? 0 : 2; e.key[0] = n[0]; }
#endif
  std::sort(entries, entries + n_entries, [](const Entry& a, const Entry& b) {
    if ((a.unread > 0) != (b.unread > 0)) return a.unread > 0;
    bool ca = a.type == ADV_TYPE_CHAT || a.type == ADV_TYPE_ROOM, cb = b.type == ADV_TYPE_CHAT || b.type == ADV_TYPE_ROOM;
    if (ca != cb) return ca;
    return a.when > b.when;
  });
}
static void fillContacts() {
  lv_obj_t* p = pages[1];
  int y = lv_obj_get_scroll_y(p);
  lv_obj_clean(p);
  loadEntries();
  int total = n_entries;
  if (!total) {
    lv_obj_t* l = label(p, "No contacts yet.\n\nTap Announce on the Home page. People nearby who do the same will appear here.", MUTED);
    lv_obj_set_width(l, 290);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_pad_top(l, 20, 0);
  }
  for (int i = 0; i < n_entries && i < MAX_ROWS; i++) {
    Entry& e = entries[i];
    Msg* m = store_.last(0, e.key);
    const char* kind = e.type == ADV_TYPE_REPEATER ? "Repeater" : e.type == ADV_TYPE_ROOM ? "Room" : e.type == ADV_TYPE_SENSOR ? "Sensor" : "Contact";
    const char* icon = e.type == ADV_TYPE_REPEATER ? LV_SYMBOL_LOOP : e.type == ADV_TYPE_ROOM ? LV_SYMBOL_LIST : e.type == ADV_TYPE_SENSOR ? LV_SYMBOL_EYE_OPEN : LV_SYMBOL_ENVELOPE;
    char when[12];
    timeText(e.when, when, sizeof(when));
    lv_obj_t* r = listRow(p, icon, e.type == ADV_TYPE_CHAT ? BLUE : MUTED, e.name, m ? m->text : kind, when, e.unread);
    lv_obj_add_event_cb(r, onContact, LV_EVENT_CLICKED, (void*)(intptr_t)i);
  }
  if (total > MAX_ROWS) {
    lv_obj_t* l = label(p, "", MUTED, &lv_font_montserrat_12);
    lv_label_set_text_fmt(l, "%d older contacts not shown", total - MAX_ROWS);
  }
  lv_obj_update_layout(p);
  lv_obj_scroll_to_y(p, y, LV_ANIM_OFF);
}

static void closeDialog(lv_event_t*) { if (dialog) { lv_obj_delete_async(dialog); dialog = NULL; } }

static int remove_idx;
static void askRemove(lv_event_t* e) {
  remove_idx = (int)(intptr_t)lv_event_get_user_data(e);
  ChannelDetails ch;
  if (dialog || !the_mesh.getChannel(remove_idx, ch)) return;
  dialog = box(lv_layer_top(), 320, 240, 0x000000);
  lv_obj_set_style_bg_opa(dialog, LV_OPA_70, 0);
  lv_obj_add_flag(dialog, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_t* d = box(dialog, 280, 130, CARD, 12);
  lv_obj_center(d);
  lv_obj_t* l = label(d, "", INK, &lv_font_montserrat_14);
  lv_label_set_text_fmt(l, "Remove %s and its messages from this device?", ch.name);
  lv_obj_set_width(l, 252);
  lv_obj_align(l, LV_ALIGN_TOP_MID, 0, 14);
  lv_obj_align(button(d, "Cancel", 120, 38, CARD_ON, INK, closeDialog), LV_ALIGN_BOTTOM_LEFT, 14, -12);
  lv_obj_align(button(d, "Remove", 120, 38, RED, BG, [](lv_event_t*) {
    ChannelDetails ch;
    if (the_mesh.getChannel(remove_idx, ch)) {
      store_.remove(1, ch.channel.secret);
      memset(&ch, 0, sizeof(ch));
      the_mesh.setChannel(remove_idx, ch);
      ui->saveChannels();
    }
    closeDialog(NULL);
    dirty = true;
  }), LV_ALIGN_BOTTOM_RIGHT, -14, -12);
}

static void joinChannel() {
  String name = lv_textarea_get_text(dlg_name), key = lv_textarea_get_text(dlg_key);
  name.trim(); key.trim();
  if (!name.length()) { lv_label_set_text(dlg_err, "Enter a name"); return; }
  ChannelDetails ch;
  memset(&ch, 0, sizeof(ch));
  if (key.length()) {
    uint8_t raw[64];
    unsigned len = key.length() <= 44 ? decode_base64((unsigned char*)key.c_str(), key.length(), raw) : 0;
    if (len != 16 && len != 32) { lv_label_set_text(dlg_err, "That key is not valid"); return; }
    memcpy(ch.channel.secret, raw, len);
  } else {   // a public hashtag channel: the key comes from its name
    if (name[0] != '#') name = "#" + name;
    name.toLowerCase();
    mesh::Utils::sha256(ch.channel.secret, 16, (const uint8_t*)name.c_str(), name.length());
  }
  strlcpy(ch.name, name.c_str(), sizeof(ch.name));
  ChannelDetails other;
  if (findChannel(ch.channel.secret, other)) { lv_label_set_text(dlg_err, "You already have this channel"); return; }
  for (int i = 0; i < MAX_GROUP_CHANNELS; i++) if (the_mesh.getChannel(i, other) && !other.name[0]) {
    the_mesh.setChannel(i, ch);
    ui->saveChannels();
    closeDialog(NULL);
    dirty = true;
    return;
  }
  lv_label_set_text(dlg_err, "No room for more channels");
}

static void pickField(lv_event_t* e) {
  lv_obj_t* t = (lv_obj_t*)lv_event_get_target(e);
  lv_obj_remove_state(t == dlg_name ? dlg_key : dlg_name, LV_STATE_FOCUSED);
  lv_keyboard_set_textarea(dlg_keys, t);
}

static void askJoin(lv_event_t*) {
  if (dialog) return;
  dialog = box(lv_layer_top(), 320, 240, BG);
  lv_obj_add_flag(dialog, LV_OBJ_FLAG_CLICKABLE);
  button(dialog, LV_SYMBOL_LEFT, 40, 30, BG, INK, closeDialog);
  lv_obj_set_pos(label(dialog, "Join channel"), 44, 7);
  dlg_err = label(dialog, "", RED, &lv_font_montserrat_12);
  lv_obj_align(dlg_err, LV_ALIGN_TOP_RIGHT, -8, 9);
  dlg_name = input(dialog, 304, "Name, e.g. #test", 30);
  lv_obj_set_pos(dlg_name, 8, 34);
  dlg_key = input(dialog, 304, "Secret key (only for private channels)", 44);
  lv_obj_set_pos(dlg_key, 8, 73);
  dlg_keys = keyboard(dialog, dlg_name, [](lv_event_t* e) { lv_event_get_code(e) == LV_EVENT_READY ? joinChannel() : closeDialog(NULL); });
  lv_obj_add_state(dlg_name, LV_STATE_FOCUSED);
  lv_obj_add_event_cb(dlg_name, pickField, LV_EVENT_CLICKED, NULL);
  lv_obj_add_event_cb(dlg_key, pickField, LV_EVENT_CLICKED, NULL);
}

static void fillChannels() {
  lv_obj_t* p = pages[2];
  int y = lv_obj_get_scroll_y(p);
  lv_obj_clean(p);
  ChannelDetails ch;
  for (int i = 0; i < MAX_GROUP_CHANNELS; i++) {
    if (!the_mesh.getChannel(i, ch) || !ch.name[0]) continue;
    Msg* m = store_.last(1, ch.channel.secret);
    char when[12] = "";
    if (m) timeText(m->ts, when, sizeof(when));
    lv_obj_t* r = listRow(p, "#", GREEN, ch.name, m ? m->text : "No messages yet", when, store_.unread(1, ch.channel.secret));
    lv_obj_add_event_cb(r, [](lv_event_t* e) {
      ChannelDetails c;
      if (the_mesh.getChannel((int)(intptr_t)lv_event_get_user_data(e), c)) openChat(1, c.channel.secret, c.name, "Channel");
    }, LV_EVENT_SHORT_CLICKED, (void*)(intptr_t)i);
    lv_obj_add_event_cb(r, askRemove, LV_EVENT_LONG_PRESSED, (void*)(intptr_t)i);
  }
  button(p, LV_SYMBOL_PLUS "  Join channel", 308, 38, CARD_ON, INK, askJoin);
  label(p, "Hold a channel to remove it", MUTED, &lv_font_montserrat_12);
  lv_obj_update_layout(p);
  lv_obj_scroll_to_y(p, y, LV_ANIM_OFF);
}

// ---------- map ----------
// Uses the same projection and zoom levels as web maps, so map images can be drawn underneath later.

static const int MAP_H = 240 - BAR - NAV;
static lv_obj_t *map_layer, *map_info, *map_msg, *map_scale, *map_bar, *share_btn;
static double map_lat, map_lon;
static int map_zoom = 13;
static bool map_placed = false, share_pos;
static uint8_t map_pick[6];
static bool map_picked = false;

static bool hasPos() { return sensors.node_lat != 0 || sensors.node_lon != 0; }
static double worldX(double lon) { return (lon + 180) / 360 * 256 * (1 << map_zoom); }
static double worldY(double lat) {
  double s = sin(constrain(lat, -85.0, 85.0) * DEG_TO_RAD);
  return (0.5 - log((1 + s) / (1 - s)) / (4 * PI)) * 256 * (1 << map_zoom);
}
static void panBy(int dx, int dy) {
  double n = 256.0 * (1 << map_zoom);
  map_lon = (worldX(map_lon) - dx) / n * 360 - 180;
  double y = (worldY(map_lat) - dy) / n;
  map_lat = atan(sinh(PI * (1 - 2 * y))) * RAD_TO_DEG;
}
static double metres(double la1, double lo1, double la2, double lo2) {
  double a = sin((la2 - la1) * DEG_TO_RAD / 2), b = sin((lo2 - lo1) * DEG_TO_RAD / 2);
  return 12742000 * asin(sqrt(a * a + cos(la1 * DEG_TO_RAD) * cos(la2 * DEG_TO_RAD) * b * b));
}
static void distText(double m, char* out, int len) {
  if (m < 1000) snprintf(out, len, "%d m", (int)m); else snprintf(out, len, m < 10000 ? "%.1f km" : "%.0f km", m / 1000);
}

static void fillMap();
static void onMarker(lv_event_t* e) {
  memcpy(map_pick, entries[(int)(intptr_t)lv_event_get_user_data(e)].key, 6);
  map_picked = true;
  dirty = true;
}
static void marker(double lat, double lon, const char* name, uint32_t color, int idx) {
  double x = worldX(lon) - worldX(map_lon) + 160, y = worldY(lat) - worldY(map_lat) + MAP_H / 2;
  if (x < -300 || x > 620 || y < -200 || y > MAP_H + 200) return;
  lv_obj_t* d = box(map_layer, 14, 14, color, 7);
  lv_obj_set_pos(d, (int)x - 7, (int)y - 7);
  lv_obj_set_style_border_width(d, 2, 0);
  lv_obj_set_style_border_color(d, C(INK), 0);
  lv_obj_set_pos(label(map_layer, name, idx < 0 ? ACCENT : INK, &lv_font_montserrat_12), (int)x + 10, (int)y - 7);
  if (idx < 0) return;
  lv_obj_add_flag(d, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_ext_click_area(d, 12);
  lv_obj_add_event_cb(d, onMarker, LV_EVENT_CLICKED, (void*)(intptr_t)idx);
}

static void fillMap() {
  ContactInfo c, picked;
  bool found = false;
  n_entries = 0;
  if (!map_placed) {   // start at our own position, or else at the first contact that shares one
    if (hasPos()) { map_lat = sensors.node_lat; map_lon = sensors.node_lon; map_placed = true; }
    auto it = the_mesh.startContactsIterator();
    while (!map_placed && it.hasNext(&the_mesh, c)) if (c.type && (c.gps_lat || c.gps_lon)) {
      map_lat = c.gps_lat / 1e6; map_lon = c.gps_lon / 1e6; map_placed = true;
    }
  }
  lv_obj_clean(map_layer);
  lv_obj_set_pos(map_layer, 0, 0);
  double mpp = 156543.03 * cos(map_lat * DEG_TO_RAD) / (1 << map_zoom), len = 1;   // metres per pixel
  while (len * 10 <= mpp * 100) len *= 10;
  len *= mpp * 100 >= len * 5 ? 5 : mpp * 100 >= len * 2 ? 2 : 1;
  char t[24];
  if (hasPos()) {
    double x = worldX(sensors.node_lon) - worldX(map_lon) + 160, y = worldY(sensors.node_lat) - worldY(map_lat) + MAP_H / 2;
    for (int i = 1; i <= 3; i++) {   // distance rings
      int d = 2 * i * len / mpp;
      if (x < -500 || x > 820 || y < -500 || y > MAP_H + 500) break;
      lv_obj_t* ring = box(map_layer, d, d, BG, LV_RADIUS_CIRCLE);
      lv_obj_set_pos(ring, (int)x - d / 2, (int)y - d / 2);
      lv_obj_set_style_bg_opa(ring, LV_OPA_TRANSP, 0);
      lv_obj_set_style_border_width(ring, 1, 0);
      lv_obj_set_style_border_color(ring, C(0x2C3644), 0);
    }
  }
  auto it = the_mesh.startContactsIterator();
  while (n_entries < MAX_ROWS && it.hasNext(&the_mesh, c)) {
    if (!c.type || (!c.gps_lat && !c.gps_lon)) continue;
    Entry& e = entries[n_entries];
    memset(&e, 0, sizeof(e));
    memcpy(e.key, c.id.pub_key, 6);
    if (map_picked && !memcmp(map_pick, e.key, 6)) { picked = c; found = true; }
    marker(c.gps_lat / 1e6, c.gps_lon / 1e6, c.name, c.type == ADV_TYPE_CHAT ? BLUE : GREEN, n_entries++);
  }
  if (hasPos()) marker(sensors.node_lat, sensors.node_lon, "Me", ACCENT, -1);
  distText(len, t, sizeof(t));
  lv_label_set_text(map_scale, t);
  lv_obj_set_width(map_bar, max(2, (int)(len / mpp)));
  show(map_scale, map_placed); show(map_bar, map_placed);
  show(map_msg, found && picked.type == ADV_TYPE_CHAT);
  if (found) {
    if (hasPos()) {
      double la = picked.gps_lat / 1e6, lo = picked.gps_lon / 1e6, dl = (lo - sensors.node_lon) * DEG_TO_RAD;
      double a = atan2(sin(dl) * cos(la * DEG_TO_RAD), cos(sensors.node_lat * DEG_TO_RAD) * sin(la * DEG_TO_RAD) - sin(sensors.node_lat * DEG_TO_RAD) * cos(la * DEG_TO_RAD) * cos(dl));
      static const char* dir[8] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
      distText(metres(sensors.node_lat, sensors.node_lon, la, lo), t, sizeof(t));
      lv_label_set_text_fmt(map_info, "%s\n%s %s", picked.name, t, dir[(int)floor(a * RAD_TO_DEG / 45 + 8.5) % 8]);
    } else lv_label_set_text(map_info, picked.name);
  } else if (!hasPos()) lv_label_set_text(map_info, "Tap " LV_SYMBOL_SETTINGS " to set your position");
  else if (!n_entries) lv_label_set_text(map_info, "No contacts share\ntheir position yet");
  else lv_label_set_text(map_info, "");
}

static void savePosition() {
  char *e1, *e2;
  const char *a = lv_textarea_get_text(dlg_name), *b = lv_textarea_get_text(dlg_key);
  double la = strtod(a, &e1), lo = strtod(b, &e2);
  if (!*a && !*b) la = lo = 0;   // both empty: forget the position
  else if (!*a || !*b || *e1 || *e2 || fabs(la) > 85 || fabs(lo) > 180) { lv_label_set_text(dlg_err, "Check the numbers"); return; }
  sensors.node_lat = la; sensors.node_lon = lo;
  prefs->advert_loc_policy = share_pos && (la || lo) ? ADVERT_LOC_SHARE : ADVERT_LOC_NONE;
  the_mesh.savePrefs();
  map_placed = false;
  closeDialog(NULL);
  dirty = true;
}
static void shareText() { lv_label_set_text(lv_obj_get_child(share_btn, 0), share_pos ? "Share when announcing: ON" : "Share when announcing: off"); }
static void askPosition(lv_event_t*) {
  if (dialog) return;
  dialog = box(lv_layer_top(), 320, 240, BG);
  lv_obj_add_flag(dialog, LV_OBJ_FLAG_CLICKABLE);
  button(dialog, LV_SYMBOL_LEFT, 40, 30, BG, INK, closeDialog);
  lv_obj_set_pos(label(dialog, "My position"), 44, 7);
  dlg_err = label(dialog, "", RED, &lv_font_montserrat_12);
  lv_obj_align(dlg_err, LV_ALIGN_TOP_RIGHT, -8, 9);
  dlg_name = input(dialog, 150, "Latitude", 12); lv_obj_set_pos(dlg_name, 8, 34);
  dlg_key = input(dialog, 150, "Longitude", 12); lv_obj_set_pos(dlg_key, 162, 34);
  if (hasPos()) { lv_textarea_set_text(dlg_name, String(sensors.node_lat, 6).c_str()); lv_textarea_set_text(dlg_key, String(sensors.node_lon, 6).c_str()); }
  share_pos = prefs->advert_loc_policy != ADVERT_LOC_NONE;
  share_btn = button(dialog, "", 304, 32, CARD_ON, INK, [](lv_event_t*) { share_pos = !share_pos; shareText(); });
  lv_obj_set_pos(share_btn, 8, 74);
  shareText();
  dlg_keys = keyboard(dialog, dlg_name, [](lv_event_t* e) { lv_event_get_code(e) == LV_EVENT_READY ? savePosition() : closeDialog(NULL); });
  lv_keyboard_set_mode(dlg_keys, LV_KEYBOARD_MODE_NUMBER);
  lv_obj_add_state(dlg_name, LV_STATE_FOCUSED);
  lv_obj_add_event_cb(dlg_name, pickField, LV_EVENT_CLICKED, NULL);
  lv_obj_add_event_cb(dlg_key, pickField, LV_EVENT_CLICKED, NULL);
}

static void onDrag(lv_event_t* e) {
  static int dx, dy;
  lv_event_code_t code = lv_event_get_code(e);
  if (code == LV_EVENT_PRESSED) dx = dy = 0;
  else if (code == LV_EVENT_PRESSING) {
    lv_point_t v; lv_indev_get_vect(lv_indev_active(), &v);
    dx += v.x; dy += v.y;
    lv_obj_set_pos(map_layer, dx, dy);
  } else {
    if (abs(dx) + abs(dy) > 6) { if (map_placed) panBy(dx, dy); } else map_picked = false;
    fillMap();
  }
}

static void buildMap() {
  lv_obj_t* p = pages[3];
  lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE);
  for (auto c : { LV_EVENT_PRESSED, LV_EVENT_PRESSING, LV_EVENT_RELEASED, LV_EVENT_PRESS_LOST }) lv_obj_add_event_cb(p, onDrag, c, NULL);
  map_layer = box(p, 320, MAP_H, BG);
  lv_obj_set_style_bg_opa(map_layer, LV_OPA_TRANSP, 0);
  lv_obj_add_flag(map_layer, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
  lv_obj_remove_flag(map_layer, LV_OBJ_FLAG_CLICKABLE);
  map_info = label(p, "", INK);
  lv_obj_set_pos(map_info, 8, 4);
  map_msg = button(p, "Message", 84, 30, BLUE, BG, [](lv_event_t*) {
    ContactInfo* c = the_mesh.lookupContactByPubKey(map_pick, 6);
    if (c) openChat(0, c->id.pub_key, c->name, "");
  });
  lv_obj_set_pos(map_msg, 8, 42);
  map_bar = box(p, 50, 3, MUTED); lv_obj_align(map_bar, LV_ALIGN_BOTTOM_LEFT, 8, -6);
  map_scale = label(p, "", MUTED, &lv_font_montserrat_12); lv_obj_align(map_scale, LV_ALIGN_BOTTOM_LEFT, 8, -11);
  static const char* icons[4] = { LV_SYMBOL_PLUS, LV_SYMBOL_MINUS, LV_SYMBOL_GPS, LV_SYMBOL_SETTINGS };
  static const lv_event_cb_t acts[4] = {
    [](lv_event_t*) { if (map_zoom < 18) map_zoom++; fillMap(); },
    [](lv_event_t*) { if (map_zoom > 3) map_zoom--; fillMap(); },
    [](lv_event_t*) { map_placed = false; fillMap(); },
    askPosition };
  for (int i = 0; i < 4; i++) lv_obj_set_pos(button(p, icons[i], 38, 36, CARD_ON, INK, acts[i]), 278, 4 + i * 41);
}

// ---------- settings ----------

enum Setting { S_CONN, S_SSID, S_PASS, S_NAME, S_FREQ, S_BW, S_SF, S_CR, S_POWER, S_ZONE, S_OFF, S_LIGHT, S_COUNT };
static const char* setting_names[S_COUNT] = { "Phone connection", "Wi-Fi network", "Wi-Fi password", "My name", "Frequency", "Bandwidth",
  "Spreading factor", "Coding rate", "Transmit power", "Time zone", "Screen off after", "Brightness" };
static int editing;
static bool need_restart = false;
static const float BWS[] = { 31.25, 41.7, 62.5, 125, 250, 500 };
static const int8_t POWERS[] = { 2, 5, 8, 10, 12, 14, 17 };
static const uint16_t OFFS[] = { 30, 60, 120, 300, 600, 0 };
static const uint8_t LIGHTS[] = { 30, 70, 120, 180, 255 };

static int optionCount(int s) {
  switch (s) { case S_CONN: return 3; case S_BW: return 6; case S_SF: return 6; case S_CR: return 4; case S_POWER: return 7;
               case S_ZONE: return 105; case S_OFF: return 6; case S_LIGHT: return 5; default: return 0; }
}
static int optionNow(int s) {
  int n = optionCount(s);
  for (int i = 0; i < n; i++) {
    if (s == S_CONN && connMode(prefs) == i) return i;
    if (s == S_BW && fabs(prefs->bw - BWS[i]) < 0.1) return i;
    if (s == S_SF && prefs->sf == i + 7) return i;
    if (s == S_CR && prefs->cr == i + 5) return i;
    if (s == S_POWER && prefs->tx_power_dbm == POWERS[i]) return i;
    if (s == S_ZONE && fabs(prefs->tz_offset - (i / 4.0f - 12)) < 0.01) return i;
    if (s == S_OFF && screenOffMs() == OFFS[i] * 1000u) return i;
    if (s == S_LIGHT && display.level == LIGHTS[i]) return i;
  }
  return -1;
}
static String optionText(int s, int i) {
  static const char* conns[] = { "Bluetooth", "Wi-Fi", "Off" };
  char t[24];
  switch (s) {
    case S_CONN: return conns[i];
    case S_BW: return String(BWS[i], BWS[i] == 31.25f ? 2 : BWS[i] < 100 ? 1 : 0) + " kHz";
    case S_SF: return String(i + 7);
    case S_CR: return "4/" + String(i + 5);
    case S_POWER: return String(POWERS[i]) + " dBm";
    case S_ZONE: { int m = (i - 48) * 15; snprintf(t, sizeof(t), "UTC%c%d:%02d", m < 0 ? '-' : '+', abs(m) / 60, abs(m) % 60); return t; }
    case S_OFF: return OFFS[i] == 0 ? String("Never") : OFFS[i] < 60 ? String(OFFS[i]) + " s" : String(OFFS[i] / 60) + " min";
    case S_LIGHT: return String((i + 1) * 20) + "%";
  }
  return "";
}
static String settingValue(int s) {
  switch (s) {
    case S_SSID: return prefs->wifi_ssid[0] ? prefs->wifi_ssid : "Not set";
    case S_PASS: return prefs->wifi_pwd[0] ? "********" : "Not set";
    case S_NAME: return prefs->node_name;
    case S_FREQ: return String(prefs->freq, 3) + " MHz";
    case S_CONN: if (prefs->wifi_enabled == CONN_WIFI && !prefs->wifi_ssid[0]) return "Bluetooth"; break;
  }
  int i = optionNow(s);
  return i >= 0 ? optionText(s, i) : s == S_POWER ? String(prefs->tx_power_dbm) + " dBm" : s == S_BW ? String(prefs->bw, 1) + " kHz" : String("Custom");
}
static void savedSetting(int s) {
  if (s >= S_FREQ && s <= S_CR) radio_driver.setParams(prefs->freq, prefs->bw, prefs->sf, prefs->cr);
  if (s == S_POWER) radio_driver.setTxPower(prefs->tx_power_dbm);
  if (s <= S_PASS) need_restart = true;
  the_mesh.savePrefs();
  closeDialog(NULL);
  dirty = true;
}
static bool applyOption(int s, int i) {
  switch (s) {
    case S_CONN:
      if (i == CONN_WIFI && !prefs->wifi_ssid[0]) return false;
      prefs->wifi_enabled = i; break;
    case S_BW: prefs->bw = BWS[i]; break;
    case S_SF: prefs->sf = i + 7; break;
    case S_CR: prefs->cr = i + 5; break;
    case S_POWER: prefs->tx_power_dbm = POWERS[i]; break;
    case S_ZONE: prefs->tz_offset = i / 4.0f - 12; break;
    case S_OFF: prefs->ui_auto_off_delay = OFFS[i]; break;
    case S_LIGHT: {
      display.level = LIGHTS[i]; display.light(true);
      File f = SPIFFS.open("/ui_light", "w");
      if (f) { f.write(LIGHTS[i]); f.close(); }
    }
  }
  savedSetting(s);
  return true;
}
static void onOption(lv_event_t* e) {
  if (!applyOption(editing, (int)(intptr_t)lv_event_get_user_data(e))) { closeDialog(NULL); toast("Enter your Wi-Fi network name first", ACCENT); }
}
static const char* applyText(int s, const char* v) {   // returns what is wrong, or NULL once saved
  switch (s) {
    case S_SSID:
      strlcpy(prefs->wifi_ssid, v, sizeof(prefs->wifi_ssid));
      if (!*v && prefs->wifi_enabled == CONN_WIFI) prefs->wifi_enabled = CONN_BLUETOOTH;
      break;
    case S_PASS:
      if (*v && strlen(v) < 8) return "At least 8 characters";
      strlcpy(prefs->wifi_pwd, v, sizeof(prefs->wifi_pwd)); break;
    case S_NAME:
      if (!*v) return "Enter a name";
      strlcpy(prefs->node_name, v, sizeof(prefs->node_name)); break;
    case S_FREQ: {
      char* end; float f = strtof(v, &end);
      if (*end || f < 410 || f > 525) return "Module range: 410 to 525";
      prefs->freq = f;
    }
  }
  savedSetting(s);
  return NULL;
}
static void saveText() {
  const char* err = applyText(editing, lv_textarea_get_text(dlg_name));
  if (err) lv_label_set_text(dlg_err, err);
}
static void onSetting(lv_event_t* e) {
  if (dialog) return;
  editing = (int)(intptr_t)lv_event_get_user_data(e);
  dialog = box(lv_layer_top(), 320, 240, BG);
  lv_obj_add_flag(dialog, LV_OBJ_FLAG_CLICKABLE);
  button(dialog, LV_SYMBOL_LEFT, 40, 30, BG, INK, closeDialog);
  lv_obj_set_pos(label(dialog, setting_names[editing]), 44, 7);
  int n = optionCount(editing);
  if (n) {
    lv_obj_t* l = box(dialog, 320, 206, BG), *sel = NULL;
    lv_obj_set_pos(l, 0, 34);
    lv_obj_add_flag(l, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(l, LV_DIR_VER);
    lv_obj_set_flex_flow(l, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(l, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(l, 5, 0);
    int cur = optionNow(editing);
    for (int i = 0; i < n; i++) {
      lv_obj_t* b = button(l, optionText(editing, i).c_str(), 304, 36, i == cur ? BLUE : CARD, i == cur ? BG : INK, onOption, (void*)(intptr_t)i);
      if (i == cur) sel = b;
    }
    if (sel) { lv_obj_update_layout(l); lv_obj_scroll_to_view(sel, LV_ANIM_OFF); }
    return;
  }
  dlg_err = label(dialog, "", RED, &lv_font_montserrat_12);
  lv_obj_align(dlg_err, LV_ALIGN_TOP_RIGHT, -8, 9);
  dlg_name = input(dialog, 304, editing == S_PASS ? "Leave empty if there is none" : "", editing == S_PASS ? 63 : editing == S_SSID ? 32 : editing == S_FREQ ? 8 : 24);
  lv_obj_set_pos(dlg_name, 8, 36);
  if (editing == S_SSID) lv_textarea_set_text(dlg_name, prefs->wifi_ssid);
  if (editing == S_NAME) lv_textarea_set_text(dlg_name, prefs->node_name);
  if (editing == S_FREQ) lv_textarea_set_text(dlg_name, String(prefs->freq, 3).c_str());
  lv_obj_set_pos(button(dialog, "Save", 304, 32, BLUE, BG, [](lv_event_t*) { saveText(); }), 8, 76);
  dlg_keys = keyboard(dialog, dlg_name, [](lv_event_t* e) { lv_event_get_code(e) == LV_EVENT_READY ? saveText() : closeDialog(NULL); });
  if (editing == S_FREQ) lv_keyboard_set_mode(dlg_keys, LV_KEYBOARD_MODE_NUMBER);
  lv_obj_add_state(dlg_name, LV_STATE_FOCUSED);
}
static void fillSettings() {
  lv_obj_t* p = pages[4];
  int y = lv_obj_get_scroll_y(p);
  lv_obj_clean(p);
  if (need_restart) button(p, "Restart to apply changes", 308, 36, ACCENT, BG, [](lv_event_t*) { ESP.restart(); });
  for (int s = 0; s < S_COUNT; s++) {
    lv_obj_t* r = box(p, 308, 38, CARD, 8);
    lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(r, C(CARD_ON), LV_STATE_PRESSED);
    lv_obj_align(label(r, setting_names[s]), LV_ALIGN_LEFT_MID, 10, 0);
    lv_obj_t* v = oneLine(label(r, settingValue(s).c_str(), BLUE), 150);
    lv_obj_set_style_text_align(v, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(v, LV_ALIGN_RIGHT_MID, -10, 0);
    lv_obj_add_event_cb(r, onSetting, LV_EVENT_CLICKED, (void*)(intptr_t)s);
  }
  lv_obj_t* l = label(p, "On Wi-Fi, anyone on the same network can connect to this device. Only use a network you trust.", MUTED, &lv_font_montserrat_12);
  lv_obj_set_width(l, 296);
  lv_obj_update_layout(p);
  lv_obj_scroll_to_y(p, y, LV_ANIM_OFF);
}

// ---------- home and navigation ----------

static int cur_page = 0;
static void goPage(int i) {
  cur_page = i;
  for (int k = 0; k < 5; k++) {
    show(pages[k], k == i);
    uint32_t col = k == i ? BLUE : MUTED;
    lv_obj_set_style_text_color(lv_obj_get_child(nav_btn[k], 0), C(col), 0);
    lv_obj_set_style_text_color(lv_obj_get_child(nav_btn[k], 1), C(col), 0);
  }
  dirty = true;
}

static lv_obj_t* page(bool list) {
  lv_obj_t* p = box(main_scr, 320, 240 - BAR - NAV, BG);
  lv_obj_set_pos(p, 0, BAR);
  if (list) {
    lv_obj_add_flag(p, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(p, LV_DIR_VER);
    lv_obj_set_flex_flow(p, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(p, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_ver(p, 6, 0);
    lv_obj_set_style_pad_row(p, 5, 0);
  }
  return p;
}

static void buildMain() {
  main_scr = lv_obj_create(NULL);
  lv_obj_set_style_bg_color(main_scr, C(BG), 0);
  lv_obj_remove_flag(main_scr, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_t* logo = label(main_scr, "ARS-AKN", ACCENT, &lv_font_montserrat_16);
  lv_obj_set_pos(logo, 10, 5);
  lv_obj_set_pos(label(main_scr, "MeshCore", MUTED, &lv_font_montserrat_12), 96, 8);
  clock_lbl = label(main_scr, "", INK);
  lv_obj_align(clock_lbl, LV_ALIGN_TOP_RIGHT, -10, 6);
  bt_lbl = label(main_scr, LV_SYMBOL_BLUETOOTH, MUTED);
  lv_obj_align(bt_lbl, LV_ALIGN_TOP_RIGHT, -60, 6);

  for (int i = 0; i < 5; i++) pages[i] = page(i == 1 || i == 2 || i == 4);
  buildMap();
  lv_obj_t* h = pages[0];
  lv_obj_t* card = box(h, 308, 64, CARD, 10);
  lv_obj_align(card, LV_ALIGN_TOP_MID, 0, 4);
  home_name = oneLine(label(card, "", INK, &lv_font_montserrat_20), 284);
  lv_obj_set_pos(home_name, 12, 8);
  home_radio = label(card, "", MUTED, &lv_font_montserrat_12);
  lv_obj_set_pos(home_radio, 12, 40);
  lv_obj_t* c1 = box(h, 151, 44, CARD, 10); lv_obj_set_pos(c1, 6, 73);
  home_count = label(c1, "", INK, &lv_font_montserrat_12); lv_obj_align(home_count, LV_ALIGN_LEFT_MID, 10, 0);
  lv_obj_t* c2 = box(h, 151, 44, CARD, 10); lv_obj_set_pos(c2, 163, 73);
  home_bt = label(c2, "", INK, &lv_font_montserrat_12); lv_obj_align(home_bt, LV_ALIGN_LEFT_MID, 10, 0);
  auto done = [](bool ok) { toast(ok ? "Announced: others can now add you" : "Radio is busy, try again", ok ? GREEN : RED); };
  static auto done_ = done;
  lv_obj_set_pos(button(h, "Announce nearby", 151, 40, BLUE, BG, [](lv_event_t*) { done_(ui->announce(false)); }), 6, 122);
  lv_obj_set_pos(button(h, "Announce to all", 151, 40, CARD_ON, INK, [](lv_event_t*) { done_(ui->announce(true)); }), 163, 122);

  static const char* names[5] = { "Home", "Contacts", "Channels", "Map", "Settings" };
  static const char* icons[5] = { LV_SYMBOL_HOME, LV_SYMBOL_ENVELOPE, LV_SYMBOL_LIST, LV_SYMBOL_GPS, LV_SYMBOL_SETTINGS };
  lv_obj_t* nav = box(main_scr, 320, NAV, CARD);
  lv_obj_align(nav, LV_ALIGN_BOTTOM_MID, 0, 0);
  for (int i = 0; i < 5; i++) {
    lv_obj_t* b = nav_btn[i] = box(nav, 64, NAV, CARD);
    lv_obj_set_pos(b, i * 64, 0);
    lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_align(label(b, icons[i], MUTED, &lv_font_montserrat_16), LV_ALIGN_TOP_MID, 0, 6);
    lv_obj_align(label(b, names[i], MUTED, &lv_font_montserrat_12), LV_ALIGN_BOTTOM_MID, 0, -4);
    nav_badge[i] = badge(b, 0);
    lv_obj_align(nav_badge[i], LV_ALIGN_TOP_MID, 22, 3);
    lv_obj_add_event_cb(b, [](lv_event_t* e) { goPage((int)(intptr_t)lv_event_get_user_data(e)); }, LV_EVENT_CLICKED, (void*)(intptr_t)i);
  }
}

static void refreshStatus() {
  char t[12] = "--:--";
  if (clockSet()) timeText(now(), t, sizeof(t));
  lv_label_set_text(clock_lbl, t);
  bool con = ui->hasConnection(), online = WiFi.status() == WL_CONNECTED;
  lv_label_set_text(bt_lbl, conn == CONN_WIFI ? LV_SYMBOL_WIFI : LV_SYMBOL_BLUETOOTH);
  lv_obj_set_style_text_color(bt_lbl, C(con ? BLUE : conn == CONN_WIFI && online ? INK : MUTED), 0);
  show(bt_lbl, conn != CONN_OFF);
  lv_label_set_text(home_name, prefs->node_name);
  lv_label_set_text_fmt(home_radio, "%s MHz   SF%d   BW %s   %d dBm", String(prefs->freq, 3).c_str(), prefs->sf, String(prefs->bw, 1).c_str(), prefs->tx_power_dbm);
  int n = store_.unread(0, NULL);
  lv_label_set_text_fmt(home_count, "Contacts: %d\nUnread: %d", the_mesh.getNumContacts(), n);
  if (conn == CONN_WIFI && online) lv_label_set_text_fmt(home_bt, "%s\nPort %d%s", WiFi.localIP().toString().c_str(), TCP_PORT, con ? ", phone on" : "");
  else if (conn == CONN_WIFI) lv_label_set_text(home_bt, "Wi-Fi\nConnecting...");
  else if (conn == CONN_OFF) lv_label_set_text(home_bt, "Phone connection\nis off");
  else if (con) lv_label_set_text(home_bt, "Phone connected");
  else lv_label_set_text_fmt(home_bt, "Phone app PIN\n%06u", (unsigned)ble_pin);
  int ch = 0, dm = 0;
  for (int i = 0; i < store_.count(); i++) if (store_.at(i).state == MSG_UNREAD) store_.at(i).channel ? ch++ : dm++;
  setBadge(nav_badge[1], dm);
  setBadge(nav_badge[2], ch);
}

#include "SmallUI.h"

// ---------- events from the mesh ----------

static void incoming(uint8_t channel, const uint8_t* key, uint32_t ts, const char* text, const char* from) {
  for (int i = store_.count() - 1, k = 0; i >= 0 && k < 30; i--, k++) {   // the sender may repeat a message until it hears our receipt
    Msg& m = store_.at(i);
    if (!channel && !m.mine() && m.in(channel, key) && m.ts == ts && !strncmp(m.text, text, sizeof(m.text) - 1)) return;
  }
  bool here = small ? smallReading(channel, key) : chat.open && chat.channel == channel && !memcmp(chat.key, key, 6);
  store_.add(channel, key, ts, here && screen_on ? MSG_READ : MSG_UNREAD, text);
  if (!here) { char t[80]; snprintf(t, sizeof(t), "%s: %s", from, text); toast(t, channel ? GREEN : BLUE); }
  wake();
  dirty = true;
  if (small && !here) {
    smallBanner(channel ? "New in " + threadName(1, key) : "Message from " + String(from), text);
    banner.message = true; banner.channel = channel; memcpy(banner.key, key, 6);
  }
  if (small && here) s_scroll = 0;
}
void UITask::onMessageRecv(mesh::Packet*, const ContactInfo& from, uint8_t type, uint32_t ts, const char* text) {
  if (type == TXT_TYPE_PLAIN || type == TXT_TYPE_SIGNED_PLAIN) incoming(0, from.id.pub_key, ts, text, from.name);
}
void UITask::onChannelMessageRecv(mesh::Packet*, ChannelDetails& ch, const char* text) { incoming(1, ch.channel.secret, now(), text, ch.name); }
void UITask::onDiscoveredContact(ContactInfo& c, bool is_new, uint8_t, const uint8_t*) {
  if (is_new && small) smallBanner("New contact", c.name);
  if (is_new) { char t[60]; snprintf(t, sizeof(t), "New: %s", c.name); toast(t); }
  dirty = true;
}
void UITask::onACKRecv(uint32_t ack) {
  for (auto& p : pending) if (p.used) for (int i = 0; i < p.tries; i++) if (p.acks[i] == ack) {
    p.used = false;
    store_.setState(p.id, MSG_DELIVERED);
    dirty = true;
    return;
  }
}

// ---------- screen, touch and USB commands ----------

static uint16_t* shot;
static int fake_x = -1, fake_y; static uint32_t fake_until;

static void flush(lv_display_t* d, const lv_area_t* a, uint8_t* px) {
  int w = lv_area_get_width(a), h = lv_area_get_height(a);
  lv_draw_sw_rgb565_swap(px, w * h);
  if (shot) for (int y = 0; y < h; y++) memcpy(shot + (a->y1 + y) * 320 + a->x1, px + y * w * 2, w * 2);
  display.lcd().pushImage(a->x1, a->y1, w, h, (lgfx::swap565_t*)px);
  lv_display_flush_ready(d);
}
static void readTouch(lv_indev_t*, lv_indev_data_t* data) {
  int32_t x, y;
  bool down = display.lcd().getTouch(&x, &y);
  if (!down && millis() < fake_until) { down = true; x = fake_x; y = fake_y; }
  if (down && !screen_on) { wake(); swallow = true; }   // the touch that wakes the screen does nothing else
  if (!down) swallow = false;
  data->state = down && !swallow ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
  if (down) { data->point.x = constrain(x, 0, 319); data->point.y = constrain(y, 0, 239); }
}

// "s" = screenshot, "t x y [ms]" = tap, "T seconds" = set the clock
static void usbCommand(char* c) {
  int x, y, ms = 80; unsigned long t;
  const char* keys = " udlrk";   // "k u" = joystick up, and d l r k
  if (c[0] == 'k' && c[1] == ' ' && c[2] > ' ' && strchr(keys, c[2])) joy::fake = (joy::Key)(strchr(keys, c[2]) - keys);
  else if (c[0] == 'j') Serial.printf("J %d %d\n", joy::level(), (int)joy::state());
  else if (c[0] == 's' && small) { drawSmall(); oledShot(ov); }
  else if (small && c[0] == 'p') { smallGo(atoi(c + 1)); s_mode = M_PAGE; }
#ifdef UI_TEST
  else if (small && c[0] == 'b') smallBanner("Message from Test", "Hello there, this is long");
#endif
  else if (c[0] == 's') {
    shot = (uint16_t*)ps_malloc(320 * 240 * 2);
    if (!shot) return;
    lv_obj_invalidate(lv_screen_active()); lv_refr_now(NULL);
    Serial.print("SHOT"); Serial.write((uint8_t*)shot, 320 * 240 * 2); Serial.flush();
    free(shot); shot = NULL;
  } else if (sscanf(c, "t %d %d %d", &x, &y, &ms) >= 2) { fake_x = x; fake_y = y; fake_until = millis() + ms; }
  else if (sscanf(c, "T %lu", &t) == 1 && t > now()) { the_mesh.getRTCClock()->setCurrentTime(t); dirty = true; }
#ifdef UI_TEST
  else if (c[0] == 'x') { SPIFFS.remove("/ui_msgs1"); Serial.println("test messages removed"); }
  else if (c[0] == 'c') {   // made-up contact and messages, for checking the screens
    ContactInfo k; memset(&k, 0, sizeof(k)); memset(k.id.pub_key, 0xA5, 32); strcpy(k.name, "Test contact"); k.type = ADV_TYPE_CHAT;
    k.out_path_len = 0; k.lastmod = now(); k.gps_lat = 10012000; k.gps_lon = 20015000; the_mesh.addContact(k);
    sensors.node_lat = 10; sensors.node_lon = 20; map_placed = false;
    incoming(0, k.id.pub_key, now(), "Hello, this is a test message that is long enough to wrap onto a second line.", k.name);
    ChannelDetails ch; the_mesh.getChannel(0, ch); incoming(1, ch.channel.secret, now(), "Sam: hi everyone on Public", ch.name);
  }
#endif
}

// Joystick together with the touch LCD: left/right change page, up/down scroll.
static void joyTouch(joy::Key k) {
  bool was_on = screen_on;
  wake();
  if (!was_on || dialog) return;
  int dy = k == joy::UP ? 60 : k == joy::DOWN ? -60 : 0;
  if (dy && (chat.open || cur_page != 3)) lv_obj_scroll_by_bounded(chat.open ? chat_list : pages[cur_page], 0, dy, LV_ANIM_ON);
  else if (chat.open) { if (k == joy::LEFT) closeChat(NULL); }
  else if (k == joy::LEFT || k == joy::RIGHT) goPage((cur_page + (k == joy::LEFT ? 4 : 1)) % 5);
}

void UITask::begin(DisplayDriver*, SensorManager*, NodePrefs* p, MultiSerialInterface* serial, BaseChatMesh*, uint32_t pin, const char*, const char*) {
  ui = this; prefs = p; ble_pin = pin; _interfaceManager = serial; conn = connMode(p);
  if (conn == CONN_WIFI) configTime(0, 0, "pool.ntp.org");   // sets the clock once online
  File lf = SPIFFS.open("/ui_light", "r");
  if (lf) { uint8_t v = lf.read(); if (v >= 20) display.level = v; lf.close(); display.light(true); }
  Serial.updateBaudRate(921600);
  entries = (Entry*)ps_calloc(MAX_CONTACTS, sizeof(Entry));
  store_.begin(SPIFFS);
  File f = SPIFFS.open("/ui_clock", "r");   // no clock battery: at least never go back in time
  uint32_t t = 0;
  if (f) { f.read((uint8_t*)&t, 4); f.close(); }
  if (t > now()) { the_mesh.getRTCClock()->setCurrentTime(t); clock_ok = 0; }
  start_clock = now() - millis() / 1000;

  user_btn.begin();
  if (small) {
    oled.start(); if (screens::oled_addr) oled.setBrightness(display.level); ov.setColorDepth(1); ov.createSprite(128, 64); small_seen = millis();
    Serial.printf("ARS-AKN UI ready (OLED %02X): %d messages\n", screens::oled_addr, store_.count());
    return;
  }
  display.lcd().setColorDepth(16);
  lv_init();
  lv_tick_set_cb([]() -> uint32_t { return millis(); });
  lv_display_t* d = lv_display_create(320, 240);
  size_t size = 320 * 24 * 2;
  void* buf = heap_caps_malloc(size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!buf) buf = ps_malloc(size);
  lv_display_set_buffers(d, buf, NULL, size, LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_display_set_flush_cb(d, flush);
  lv_theme_t* th = lv_theme_default_init(d, C(BLUE), C(ACCENT), true, &lv_font_montserrat_14);
  lv_display_set_theme(d, th);
  lv_indev_t* in = lv_indev_create();
  lv_indev_set_type(in, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(in, readTouch);
  lv_indev_set_long_press_time(in, 700);
  buildMain();
  buildChat();
  goPage(0);
  lv_screen_load(main_scr);
  Serial.printf("ARS-AKN UI ready: internal %u, PSRAM %u free, %d messages\n", (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)ESP.getFreePsram(), store_.count());
}

void UITask::loop() {
  static uint32_t status_at = 0, clock_at = 0, fill_at = 0;
  static char cmd[40]; static int len = 0;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n') { cmd[len] = 0; len = 0; usbCommand(cmd); }
    else if (len < (int)sizeof(cmd) - 1) cmd[len++] = c;
  }
  checkPending();
  if ((!clock_at || millis() - clock_at > 900000) && clockSet()) {
    clock_at = millis();
    uint32_t t = now();
    File f = SPIFFS.open("/ui_clock", "w");
    if (f) { f.write((uint8_t*)&t, 4); f.close(); }
  }
  if (small) return loopSmall();
  joy::Key k = joy::read();
  if (k != joy::NONE) joyTouch(k);
  if (user_btn.check() == BUTTON_EVENT_CLICK) {   // BOOT button: screen on or off
    if (screen_on) { screen_on = false; display.light(false); } else wake();
  }
  if (screen_on && screenOffMs() && lv_display_get_inactive_time(NULL) > screenOffMs()) { screen_on = false; display.light(false); }
  if (toast_box && millis() > toast_until) { lv_obj_delete(toast_box); toast_box = NULL; }
  bool touching = lv_indev_get_state(lv_indev_get_next(NULL)) == LV_INDEV_STATE_PRESSED;
  if (screen_on && dirty && !touching && millis() - fill_at > 300) {
    dirty = false; fill_at = millis(); status_at = 0;
    if (chat.open) { store_.markRead(chat.channel, chat.key); fillChat(); }
    else if (cur_page == 1) fillContacts();
    else if (cur_page == 2) fillChannels();
    else if (cur_page == 3) fillMap();
    else if (cur_page == 4) fillSettings();
  }
  if (screen_on && (!status_at || millis() - status_at > 2000)) { status_at = millis() | 1; refreshStatus(); }
  lv_timer_handler();
}

// ---------- device address ----------

void pickScreen() { joy::load(); small = screens::useOled(); }

void useOwnAddress() {
  uint8_t mac[6];
  File f = SPIFFS.open("/ui_mac", "r");
  bool ok = f && f.read(mac, 6) == 6;
  if (f) f.close();
  if (!ok) {
    esp_fill_random(mac, 6);
    mac[0] = (mac[0] & 0xFC) | 0x02;   // a private, single-device address
    f = SPIFFS.open("/ui_mac", "w");
    ok = f && f.write(mac, 6) == 6;
    if (f) f.close();
  }
  if (ok) ok = esp_base_mac_addr_set(mac) == ESP_OK;   // if it can't be kept, stay on the factory address
  uint8_t bt[6];
  esp_read_mac(bt, ESP_MAC_BT);
  Serial.printf("Own address %s, Bluetooth %02X:%02X:%02X:%02X:%02X:%02X\n", ok ? "set" : "FAILED", bt[0], bt[1], bt[2], bt[3], bt[4], bt[5]);
}
