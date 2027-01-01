#include "esp_ota_ops.h"
#include "variant.h"
#include "NodeDB.h"
#include "FindScreen.h"
#include "Joystick.h"
#include "input/InputBroker.h"

static bool small = false; // using the OLED instead of the touch LCD

// Return to the startup menu on the next reset, if a menu is installed.
void earlyInitVariant()
{
    const esp_partition_t *menu = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, NULL);
    esp_app_desc_t desc;
    if (menu && esp_ota_get_partition_description(menu, &desc) == ESP_OK)
        esp_ota_set_boot_partition(menu);
    small = screens::useOled(); // before I2C and the LCD start
}

// The touch interface needs Bluetooth off; the OLED pages work with it on. Switch only when the screen was changed.
void touchDuaPickScreen()
{
    nvs_handle_t h;
    if (nvs_open("arsakn", NVS_READWRITE, &h) != ESP_OK)
        return;
    uint8_t last = 0;
    nvs_get_u8(h, "mtoled", &last);
    LOG_INFO("Screen: %s (OLED address 0x%02x)", small ? "OLED" : "touch LCD", screens::oled_addr);
    if (small != (last != 0)) {
        config.display.displaymode = small ? meshtastic_Config_DisplayConfig_DisplayMode_DEFAULT
                                           : meshtastic_Config_DisplayConfig_DisplayMode_COLOR;
        config.bluetooth.enabled = small && !config.network.wifi_enabled;
        if (nodeDB->saveToDisk(SEGMENT_CONFIG)) {
            nvs_set_u8(h, "mtoled", small);
            nvs_commit(h);
        }
    }
    nvs_close(h);
}

// Joystick for the OLED pages. The touch interface does not use it.
class TouchDuaJoystick : public Observable<const InputEvent *>, public concurrency::OSThread
{
    joy::Key last = joy::NONE;
    uint32_t since = 0, next = 0;
    bool longSent = false;

    void send(input_broker_event what)
    {
        InputEvent e = {};
        e.source = "joystick";
        e.inputEvent = what;
        notifyObservers(&e);
    }
    static input_broker_event direction(joy::Key k)
    {
        return k == joy::UP     ? INPUT_BROKER_UP
               : k == joy::DOWN ? INPUT_BROKER_DOWN
               : k == joy::LEFT ? INPUT_BROKER_LEFT
                                : INPUT_BROKER_RIGHT;
    }

  public:
    TouchDuaJoystick() : concurrency::OSThread("Joystick") { inputBroker->registerSource(this); }
    int32_t runOnce() override
    {
        joy::Key k = joy::state();
        if (k != last) {
            if (last == joy::OK && !longSent)
                send(INPUT_BROKER_SELECT);
            last = k;
            since = millis();
            LOG_DEBUG("Joystick: %d at %d mV", (int)k, joy::level());
            next = since + 500;
            longSent = false;
            if (k != joy::NONE && k != joy::OK)
                send(direction(k));
        } else if (k == joy::OK && !longSent && millis() - since > 600) {
            longSent = true;
            send(INPUT_BROKER_SELECT_LONG);
        } else if ((k == joy::UP || k == joy::DOWN) && (int32_t)(millis() - next) >= 0) {
            next = millis() + 200;
            send(direction(k));
        }
        return 20;
    }
};

void lateInitVariant()
{
    bool found = joy::load();
    LOG_INFO("Joystick: %s", found ? "set up" : "not set up");
    if (small && found && inputBroker)
        new TouchDuaJoystick();
}
