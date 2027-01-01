// ARS-AKN touch interface for MeshCore.
#pragma once
#include <helpers/ui/AbstractUITask.h>
#include <helpers/BaseChatMesh.h>

// How the phone app connects. Kept in prefs.wifi_enabled; Wi-Fi without a network name falls back to Bluetooth.
enum ConnMode { CONN_BLUETOOTH = 0, CONN_WIFI = 1, CONN_OFF = 2 };
static inline int connMode(NodePrefs* p) {
  return p->wifi_enabled == CONN_OFF ? CONN_OFF : p->wifi_enabled && p->wifi_ssid[0] ? CONN_WIFI : CONN_BLUETOOTH;
}

// Gives MeshCore its own random address, made once and kept in its storage. Call before Bluetooth or Wi-Fi starts.
void useOwnAddress();
void pickScreen();   // touch LCD or OLED; call before the screen starts

class UITask : public AbstractUITask {
public:
  UITask(mesh::MainBoard* board, DisplayDriver* = NULL) : AbstractUITask(board) { }
  void begin(DisplayDriver* display, SensorManager* sensors, NodePrefs* prefs, MultiSerialInterface* serial,
             BaseChatMesh* mesh, uint32_t ble_pin, const char* ver, const char* build_date);
  void loop() override;
  void notify(UIEventType t = UIEventType::none) override { }

  // MeshEventListener
  void onMessageRecv(mesh::Packet* pkt, const ContactInfo& from, uint8_t txt_type, uint32_t sender_timestamp, const char* text) override;
  void onChannelMessageRecv(mesh::Packet* pkt, ChannelDetails& ch, const char* text) override;
  void onQueueSizeChanged(int) override { }
  void onDiscoveredContact(ContactInfo& contact, bool is_new, uint8_t path_len, const uint8_t* path) override;
  void onACKRecv(uint32_t ack_crc) override;

  // used by the screens (kept here because MyMesh only opens its internals to this class)
  bool sendDirect(ContactInfo& to, uint32_t ts, uint8_t attempt, const char* text, uint32_t& ack, uint32_t& timeout);
  bool sendChannel(ChannelDetails& ch, uint32_t ts, const char* text);
  bool announce(bool whole_mesh);
  void saveChannels();
};
