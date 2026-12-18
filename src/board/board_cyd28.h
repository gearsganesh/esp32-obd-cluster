// ESP32-2432S028R "Cheap Yellow Display" - 2.8" 320x240 ILI9341 + XPT2046 resistive touch.
// Display and touch are on separate SPI buses on this board.
//
//   TFT : SCK 14  MOSI 13  MISO 12  CS 15  DC 2   BL 21   (HSPI)
//   TOUCH: SCK 25 MOSI 32  MISO 39  CS 33  IRQ 36         (VSPI)
//
// Some newer CYD revisions (two USB ports) use an ST7789 panel: build with
// -D CYD_ST7789 if colours look inverted or the image is garbled.
#pragma once
#define LGFX_USE_V1
#include <LovyanGFX.hpp>

#define BOARD_NAME "ESP32-2432S028R 2.8\""
#define BOARD_ROTATION 1
#define BOARD_ROUND 0
#define BOARD_TOUCH_CAL 1

class LGFX : public lgfx::LGFX_Device {
#ifdef CYD_ST7789
  lgfx::Panel_ST7789 _panel;
#else
  lgfx::Panel_ILI9341 _panel;
#endif
  lgfx::Bus_SPI _bus;
  lgfx::Light_PWM _light;
  lgfx::Touch_XPT2046 _touch;

public:
  LGFX() {
    {
      auto cfg = _bus.config();
      cfg.spi_host = SPI2_HOST;   // HSPI
      cfg.spi_mode = 0;
      cfg.freq_write = 55000000;  // drop to 40000000 if you see artefacts
      cfg.freq_read = 16000000;
      cfg.spi_3wire = false;
      cfg.use_lock = true;
      cfg.dma_channel = SPI_DMA_CH_AUTO;
      cfg.pin_sclk = 14;
      cfg.pin_mosi = 13;
      cfg.pin_miso = 12;
      cfg.pin_dc = 2;
      _bus.config(cfg);
      _panel.setBus(&_bus);
    }
    {
      auto cfg = _panel.config();
      cfg.pin_cs = 15;
      cfg.pin_rst = -1;
      cfg.pin_busy = -1;
      cfg.panel_width = 240;
      cfg.panel_height = 320;
      cfg.offset_x = 0;
      cfg.offset_y = 0;
      cfg.offset_rotation = 0;
      cfg.readable = true;
#ifdef CYD_ST7789
      cfg.invert = true;
#else
      cfg.invert = false;
#endif
      cfg.rgb_order = false;
      cfg.dlen_16bit = false;
      cfg.bus_shared = false;
      _panel.config(cfg);
    }
    {
      auto cfg = _light.config();
      cfg.pin_bl = 21;
      cfg.invert = false;
      cfg.freq = 12000;
      cfg.pwm_channel = 7;
      _light.config(cfg);
      _panel.setLight(&_light);
    }
    {
      auto cfg = _touch.config();
      cfg.x_min = 300;
      cfg.x_max = 3900;
      cfg.y_min = 200;
      cfg.y_max = 3700;
      cfg.pin_int = -1;
      cfg.bus_shared = false;
      cfg.offset_rotation = 0;
      cfg.spi_host = SPI3_HOST;   // VSPI
      cfg.freq = 1000000;
      cfg.pin_sclk = 25;
      cfg.pin_mosi = 32;
      cfg.pin_miso = 39;
      cfg.pin_cs = 33;
      _touch.config(cfg);
      _panel.setTouch(&_touch);
    }
    setPanel(&_panel);
  }
};
