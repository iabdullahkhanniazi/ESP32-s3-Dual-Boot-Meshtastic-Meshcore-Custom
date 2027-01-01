# Changes this board needs in the MeshCore source. Safe to run more than once.
import sys
def patch(path, pairs):
    t = open(path).read()
    for old, new in pairs:
        if new in t: continue
        if old not in t: sys.exit("patch failed in %s: %s" % (path, old[:60]))
        t = t.replace(old, new, 1)
    open(path, 'w').write(t)
patch('examples/companion_radio/main.cpp', [
    # find the screen before anything uses its pins
    ('  board.begin();\n', '  pickScreen();\n  board.begin();\n'),
    # own storage area
    ('  SPIFFS.begin(true);', '  SPIFFS.begin(true, "/spiffs", 10, SPIFFS_LABEL);'),
    # own Bluetooth/Wi-Fi address, so phones don't mix this up with Meshtastic
    ('  SPIFFS.begin(true, "/spiffs", 10, SPIFFS_LABEL);\n', '  SPIFFS.begin(true, "/spiffs", 10, SPIFFS_LABEL);\n  useOwnAddress();\n'),
    # one phone connection at a time: Bluetooth or Wi-Fi
    ('  bluetooth_interface.begin((const char *) prefix, ble_name, the_mesh.getBLEPin());\n  interface_manager.addInterface(InterfaceType::Bluetooth, &bluetooth_interface);',
     '  if (connMode(the_mesh.getNodePrefs()) == CONN_BLUETOOTH) {\n  bluetooth_interface.begin((const char *) prefix, ble_name, the_mesh.getBLEPin());\n  interface_manager.addInterface(InterfaceType::Bluetooth, &bluetooth_interface);\n  }'),
    ('  wifi_enabled = the_mesh.getNodePrefs()->wifi_enabled;', '  wifi_enabled = connMode(the_mesh.getNodePrefs()) == CONN_WIFI;'),
])
patch('examples/companion_radio/MyMesh.h', [
    ('class MyMesh : public BaseChatMesh, public DataStoreHost {\n', 'class MyMesh : public BaseChatMesh, public DataStoreHost {\n  friend class UITask;\n'),
])
patch('examples/companion_radio/MyMesh.cpp', [
    # the Wi-Fi port has no password, so never hand out the private key over it
    ('#if ENABLE_PRIVATE_KEY_EXPORT\n    uint8_t reply[65];', '#if ENABLE_PRIVATE_KEY_EXPORT\n    if (connMode(&_prefs) == CONN_WIFI) { writeDisabledFrame(); return; }\n    uint8_t reply[65];'),
])
