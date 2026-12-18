// Generic 2.8" ILI9341 SPI module (red PCB, 320x240) with XPT2046 touch,
// wired to a plain ESP32 DevKit. Display and touch share the VSPI bus.
//
//   Module pin   ESP32
//   VCC          3V3 (or 5V if the module has a regulator)
//   GND          GND
//   CS           GPIO 15
//   RESET        GPIO 4
//   DC/RS        GPIO 2
//   SDI(MOSI)    GPIO 23   <- also T_DIN
//   SCK          GPIO 18   <- also T_CLK
//   LED          GPIO 32   (PWM backlight; or tie to 3V3)
//   SDO(MISO)    GPIO 19   <- also T_DO
//   T_CS         GPIO 21
//   T_IRQ        not used
//
// Change the pin numbers below to match your wiring.
#pragma once
#define LGFX_USE_V1
#include <LovyanGFX.hpp>

#define BOARD_NAME "ILI9341 2.8\" module"
#define BOARD_ROTATION 1
#define BOARD_ROUND 0
#define BOARD_TOUCH_CAL 1

#define PIN_SCLK 18
#define PIN_MOSI 23
#define PIN_MISO 19
#define PIN_LCD_CS 15
#define PIN_LCD_DC 2
#define PIN_LCD_RST 4
#define PIN_LCD_BL 32
#define PIN_TOUCH_CS 21

class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_ILI9341 _panel;
  lgfx::Bus_SPI _bus;
  lgfx::Light_PWM _light;
  lgfx::Touch_XPT2046 _touch;

public:
  LGFX() {
    {
      auto cfg = _bus.config();
      cfg.spi_host = SPI3_HOST;   // VSPI
      cfg.spi_mode = 0;
      cfg.freq_write = 40000000;
      cfg.freq_read = 16000000;
      cfg.spi_3wire = false;
      cfg.use_lock = true;
      cfg.dma_channel = SPI_DMA_CH_AUTO;
      cfg.pin_sclk = PIN_SCLK;
      cfg.pin_mosi = PIN_MOSI;
      cfg.pin_miso = PIN_MISO;
      cfg.pin_dc = PIN_LCD_DC;
      _bus.config(cfg);
      _panel.setBus(&_bus);
    }
    {
      auto cfg = _panel.config();
      cfg.pin_cs = PIN_LCD_CS;
      cfg.pin_rst = PIN_LCD_RST;
      cfg.pin_busy = -1;
      cfg.panel_width = 240;
      cfg.panel_height = 320;
      cfg.offset_rotation = 0;
      cfg.readable = true;
      cfg.invert = false;
      cfg.rgb_order = false;
      cfg.dlen_16bit = false;
      cfg.bus_shared = true;      // touch on the same bus
      _panel.config(cfg);
    }
    {
      auto cfg = _light.config();
      cfg.pin_bl = PIN_LCD_BL;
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
      cfg.bus_shared = true;
      cfg.offset_rotation = 0;
      cfg.spi_host = SPI3_HOST;
      cfg.freq = 1000000;
      cfg.pin_sclk = PIN_SCLK;
      cfg.pin_mosi = PIN_MOSI;
      cfg.pin_miso = PIN_MISO;
      cfg.pin_cs = PIN_TOUCH_CS;
      _touch.config(cfg);
      _panel.setTouch(&_touch);
    }
    setPanel(&_panel);
  }
};
