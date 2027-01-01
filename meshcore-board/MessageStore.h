// Message history: kept in PSRAM and in MeshCore's own flash storage.
#pragma once
#include <Arduino.h>
#include <FS.h>

enum MsgState : uint8_t { MSG_UNREAD, MSG_READ, MSG_SENDING, MSG_SENT, MSG_DELIVERED, MSG_FAILED };

struct Msg {
  uint32_t id, ts;
  uint8_t channel;   // 1 = channel, 0 = direct
  uint8_t key[6];    // start of the contact's public key, or of the channel's secret
  uint8_t state;     // MsgState
  char text[172];
  bool mine() const { return state >= MSG_SENDING; }
  bool in(uint8_t ch, const uint8_t* k) const { return channel == ch && !memcmp(key, k, 6); }
};

class MessageStore {
  static const int CAP = 400, DROP = 100;
  fs::FS* _fs = NULL;
  Msg* _m = NULL;
  int _n = 0;
  uint32_t _next = 1;
  void rewrite();
public:
  bool begin(fs::FS& fs);
  int count() const { return _n; }
  Msg& at(int i) { return _m[i]; }
  Msg* byId(uint32_t id);
  uint32_t add(uint8_t channel, const uint8_t* key, uint32_t ts, uint8_t state, const char* text);
  void setState(uint32_t id, uint8_t state);
  int unread(uint8_t channel, const uint8_t* key);   // key NULL = all
  void markRead(uint8_t channel, const uint8_t* key);
  Msg* last(uint8_t channel, const uint8_t* key);
  void remove(uint8_t channel, const uint8_t* key);
};
