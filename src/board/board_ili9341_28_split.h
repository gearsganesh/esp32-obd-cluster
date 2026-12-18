// Generic 2.8" ILI9341 SPI module (red PCB, 320x240) with XPT2046 touch on its
// OWN SPI bus, wired to a plain ESP32 DevKit. This is the "nova-box" bench unit
// (the same wiring as the earlier ESP32 Pod project): no pin is shared between
// display and touch, and the backlight is tied straight to 3V3.
//
//   Module pin   ESP32
//   VCC          5V (VIN), J1 open so the module's regulator makes 3.3 V
//   GND          GND
//   CS           GPIO 15
//   RESET        GPIO 4
//   DC/RS        GPIO 2
//   SDI(MOSI)    GPIO 23
//   SCK          GPIO 18
//   LED          3V3  (always on: the brightness setting has no effect)
//   SDO(MISO)    GPIO 19
//   T_CLK        GPIO 14
//   T_CS         GPIO 21
//   T_DIN        GPIO 13
//   T_DO         GPIO 35  (input-only pin, fine for MISO)
//   T_IRQ        GPIO 27
#pragma once
#define LGFX_USE_V1
#include <LovyanGFX.hpp>

#define BOARD_NAME "ILI9341 2.8\" split-bus"
// This glass is natively LANDSCAPE (320x240 GRAM, ILI9342-style), not the usual
// portrait ILI9341 layout. Measured with the old Pod firmware (TFT_eSPI), which
// drew correctly: MADCTL 0x48 (MX|BGR) / 0x88 (MY|BGR), no row/column swap.
// LovyanGFX rotation 6 = MX(|MH) -> same as the Pod's default direction;
// use 4 (MY) to flip the picture 180 degrees.
#define BOARD_ROTATION 6
#define BOARD_ROUND 0
#define BOARD_TOUCH_CAL 1
// Default touch mapping until a 4-corner calibration is saved. Measured on the
// bench unit (2026-12-11): the touch film is portrait, so its axes are swapped
// against this landscape glass. Raw Y runs right->left (~3850..200), raw X runs
// top->bottom inverted (~3800..300). (Left/right confirmed by hand 2026-12-11.)
#define BOARD_TOUCH_RAW_MAP 1
#define TOUCH_RY_LEFT   3850
#define TOUCH_RY_RIGHT  200
#define TOUCH_RX_TOP    3800
#define TOUCH_RX_BOTTOM 300

class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_ILI9341 _panel;
  lgfx::Bus_SPI _bus;
  lgfx::Touch_XPT2046 _touch;

public:
  LGFX() {
    {
      auto cfg = _bus.config();
      cfg.spi_host = SPI3_HOST;   // VSPI, native pins 18/19/23
      cfg.spi_mode = 0;
      cfg.freq_write = 27000000;  // 40 MHz streaks over jumper wires
      cfg.freq_read = 16000000;
      cfg.spi_3wire = false;
      cfg.use_lock = true;
      cfg.dma_channel = SPI_DMA_CH_AUTO;
      cfg.pin_sclk = 18;
      cfg.pin_mosi = 23;
      cfg.pin_miso = 19;
      cfg.pin_dc = 2;
      _bus.config(cfg);
      _panel.setBus(&_bus);
    }
    {
      auto cfg = _panel.config();
      cfg.pin_cs = 15;
      cfg.pin_rst = 4;
      cfg.pin_busy = -1;
      cfg.memory_width = 320;
      cfg.memory_height = 240;
      cfg.panel_width = 320;
      cfg.panel_height = 240;
      cfg.offset_rotation = 0;
      cfg.readable = true;
      cfg.invert = false;
      cfg.rgb_order = false;
      cfg.dlen_16bit = false;
      cfg.bus_shared = false;     // touch has its own bus
      _panel.config(cfg);
    }
    {
      auto cfg = _touch.config();
      cfg.x_min = 300;
      cfg.x_max = 3900;
      cfg.y_min = 200;
      cfg.y_max = 3700;
      cfg.pin_int = 27;
      cfg.bus_shared = false;
      cfg.offset_rotation = 0;
      cfg.spi_host = SPI2_HOST;   // HSPI, routed to 14/13/35
      cfg.freq = 1000000;
      cfg.pin_sclk = 14;
      cfg.pin_mosi = 13;
      cfg.pin_miso = 35;
      cfg.pin_cs = 21;
      _touch.config(cfg);
      _panel.setTouch(&_touch);
    }
    setPanel(&_panel);
  }
};
