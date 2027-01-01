#include "MessageStore.h"
#define FILE_NAME "/ui_msgs1"

bool MessageStore::begin(fs::FS& fs) {
  _fs = &fs;
  _m = (Msg*)ps_calloc(CAP, sizeof(Msg));
  if (!_m) return false;
  File f = fs.open(FILE_NAME, "r");
  if (f) {
    int total = f.size() / sizeof(Msg), skip = total > CAP - DROP ? total - (CAP - DROP) : 0;
    f.seek(skip * sizeof(Msg));
    while (_n < CAP && f.read((uint8_t*)&_m[_n], sizeof(Msg)) == sizeof(Msg)) {
      Msg& m = _m[_n++];
      m.text[sizeof(m.text) - 1] = 0;
      if (m.state == MSG_SENDING) m.state = MSG_FAILED;   // power was lost before the answer came
      if (m.id >= _next) _next = m.id + 1;
    }
    f.close();
    if (skip) rewrite();
  }
  return true;
}

void MessageStore::rewrite() {
  File f = _fs->open(FILE_NAME, "w");
  if (!f) return;
  f.write((uint8_t*)_m, _n * sizeof(Msg));
  f.close();
}

Msg* MessageStore::byId(uint32_t id) {
  for (int i = _n - 1; i >= 0; i--) if (_m[i].id == id) return &_m[i];
  return NULL;
}

uint32_t MessageStore::add(uint8_t channel, const uint8_t* key, uint32_t ts, uint8_t state, const char* text) {
  if (!_m) return 0;
  bool full = _n == CAP;
  if (full) { memmove(_m, _m + DROP, (CAP - DROP) * sizeof(Msg)); _n -= DROP; }
  Msg& m = _m[_n++];
  memset(&m, 0, sizeof(m));
  m.id = _next++; m.ts = ts; m.channel = channel; m.state = state;
  memcpy(m.key, key, 6);
  strlcpy(m.text, text, sizeof(m.text));
  if (full) rewrite();
  else {
    File f = _fs->open(FILE_NAME, "a");
    if (f) { f.write((uint8_t*)&m, sizeof(m)); f.close(); }
  }
  return m.id;
}

void MessageStore::setState(uint32_t id, uint8_t state) {
  Msg* m = byId(id);
  if (!m || m->state == state) return;
  m->state = state;
  File f = _fs->open(FILE_NAME, "r+");
  if (f) { f.seek((m - _m) * sizeof(Msg)); f.write((uint8_t*)m, sizeof(Msg)); f.close(); }
}

int MessageStore::unread(uint8_t channel, const uint8_t* key) {
  int c = 0;
  for (int i = 0; i < _n; i++) if (_m[i].state == MSG_UNREAD && (!key || _m[i].in(channel, key))) c++;
  return c;
}

void MessageStore::markRead(uint8_t channel, const uint8_t* key) {
  bool any = false;
  for (int i = 0; i < _n; i++) if (_m[i].state == MSG_UNREAD && _m[i].in(channel, key)) { _m[i].state = MSG_READ; any = true; }
  if (any) rewrite();
}

Msg* MessageStore::last(uint8_t channel, const uint8_t* key) {
  for (int i = _n - 1; i >= 0; i--) if (_m[i].in(channel, key)) return &_m[i];
  return NULL;
}

void MessageStore::remove(uint8_t channel, const uint8_t* key) {
  int n = 0;
  for (int i = 0; i < _n; i++) if (!_m[i].in(channel, key)) { if (n != i) _m[n] = _m[i]; n++; }
  if (n != _n) { _n = n; rewrite(); }
}
