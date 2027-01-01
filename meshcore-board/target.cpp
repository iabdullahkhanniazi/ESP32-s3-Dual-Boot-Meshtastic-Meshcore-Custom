#include <Arduino.h>
#include "target.h"

TouchDuaBoard board;
static SPIClass spi(FSPI); // the screen and touch use the other SPI controller
RADIO_CLASS radio = new Module(P_LORA_NSS, P_LORA_DIO_0, P_LORA_RESET, P_LORA_DIO_1, spi);
WRAPPER_CLASS radio_driver(radio, board);
ESP32RTCClock fallback_clock;
AutoDiscoverRTCClock rtc_clock(fallback_clock);
SensorManager sensors;
DISPLAY_CLASS display;
MomentaryButton user_btn(PIN_USER_BTN, 1000, true);
UITask ui_task(&board, &display);

TouchDuaPanel::TouchDuaPanel() {
  { auto c = bus.config(); c.spi_host = SPI3_HOST; c.freq_write = 40000000; c.freq_read = 16000000;
    c.pin_sclk = 10; c.pin_mosi = 11; c.pin_miso = 3; c.pin_dc = 12; c.dma_channel = SPI_DMA_CH_AUTO; c.use_lock = true;
    bus.config(c); panel.setBus(&bus); }
  { auto c = panel.config(); c.pin_cs = 14; c.pin_rst = 13; c.panel_width = 240; c.panel_height = 320;
    c.invert = false; c.rgb_order = false; c.bus_shared = true; panel.config(c); }
  { auto c = light.config(); c.pin_bl = 9; c.freq = 44000; c.pwm_channel = 7; light.config(c); panel.setLight(&light); }
  { auto c = touch.config(); c.spi_host = SPI3_HOST; c.freq = 2500000; c.pin_sclk = 10; c.pin_mosi = 11; c.pin_miso = 3;
    c.pin_cs = 8; c.pin_int = 18; c.bus_shared = true; c.x_min = 300; c.x_max = 3900; c.y_min = 300; c.y_max = 3900;
    c.offset_rotation = 6; touch.config(c); panel.setTouch(&touch); }
  setPanel(&panel);
}

bool radio_init() {
  fallback_clock.begin();
  rtc_clock.begin(Wire);
  spi.begin(P_LORA_SCLK, P_LORA_MISO, P_LORA_MOSI);
  return radio.std_init(&spi);
}

mesh::LocalIdentity radio_new_identity() {
  RadioNoiseListener rng(radio);
  return mesh::LocalIdentity(&rng);
}
