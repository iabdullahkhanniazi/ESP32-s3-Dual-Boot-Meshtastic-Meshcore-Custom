// ESP32-S3 N16R8 + ILI9341 / XPT2046 + Ra-02 board, started from the ARS-AKN menu.
#pragma once
#include <esp_ota_ops.h>
#include <helpers/ESP32Board.h>
#include <helpers/ui/LGFXDisplay.h>
#include <helpers/ui/MomentaryButton.h>

class TouchDuaBoard : public ESP32Board {
public:
  void begin() {
    // Return to the startup menu on the next reset, if a menu is installed.
    const esp_partition_t *menu = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, NULL);
    esp_app_desc_t desc;
    if (menu && esp_ota_get_partition_description(menu, &desc) == ESP_OK) esp_ota_set_boot_partition(menu);
    ESP32Board::begin();
  }
  uint32_t getIRQGpio() override { return P_LORA_DIO_0; }
  const char *getManufacturerName() const override { return "ARS-AKN"; }
};

class TouchDuaPanel : public lgfx::LGFX_Device {
  lgfx::Panel_ILI9341 panel; lgfx::Bus_SPI bus; lgfx::Light_PWM light; lgfx::Touch_XPT2046 touch;
public:
  TouchDuaPanel();
};

class TouchDuaDisplay : public LGFXDisplay {
  TouchDuaPanel panel;
public:
  TouchDuaDisplay() : LGFXDisplay(320, 240, panel) {}
  bool begin() { bool ok = LGFXDisplay::begin(); light(true); return ok; }
  uint8_t level = 180;
  void light(bool on) { panel.setBrightness(on ? level : 0); }
  TouchDuaPanel &lcd() { return panel; }
};
