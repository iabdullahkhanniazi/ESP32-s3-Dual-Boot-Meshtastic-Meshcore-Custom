// ESP32-S3 N16R8 + 2.8" ILI9341 / XPT2046 + Ra-02 (SX1278, 433 MHz)
// Screen and touch pins are in platformio.ini. GPIO 35-37 belong to the PSRAM.
#pragma once

#define HAS_TOUCHSCREEN 0 // only for the standard OLED pages; the touch interface has its own driver

#define BUTTON_PIN 0 // BOOT button
#define BUTTON_NEED_PULLUP

// Free pins. The ESP32-S3 defaults (8 and 9) are touch CS and the backlight here.
#define I2C_SDA 21 // OLED
#define I2C_SCL 2

#define HAS_GPS 0
#undef GPS_RX_PIN
#undef GPS_TX_PIN

#define USE_RF95
#define RF95_MAX_POWER 17 // Ra-02 is rated for 18 dBm
#define LORA_SCK 7
#define LORA_MISO 6
#define LORA_MOSI 5
#define LORA_CS 4
#define LORA_RESET 15
#define LORA_DIO0 16
#define LORA_DIO1 17
#define LORA_DIO2 RADIOLIB_NC

#ifdef __cplusplus
void touchDuaPickScreen(); // after the settings are loaded: touch interface on the LCD, standard pages on the OLED
#endif
