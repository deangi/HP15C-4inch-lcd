#pragma once
#define LGFX_USE_V1
#include <LovyanGFX.hpp>

// ── CYD pin map ──────────────────────────────────────────────────────────────
#define LCD_MOSI  13
#define LCD_MISO  12
#define LCD_SCK   14
#define LCD_CS    15
#define LCD_RST   -1
#define LCD_DC     2
#define LCD_BL    21

#define TOUCH_MOSI  32
#define TOUCH_MISO  39
#define TOUCH_SCK   25
#define TOUCH_CS    33
#define TOUCH_IRQ   36

// ── Touch raw calibration (from HamClockCYD; adjust if touch is off) ─────────
// Raw ADC range from XPT2046 when screen touched at edges (portrait orientation)
#define TOUCH_X_MIN  200
#define TOUCH_X_MAX 3700
#define TOUCH_Y_MIN  240
#define TOUCH_Y_MAX 3800

class LGFX : public lgfx::LGFX_Device
{
  lgfx::Panel_ILI9341  _panel_instance;
  lgfx::Bus_SPI        _bus_instance;
  lgfx::Touch_XPT2046  _touch_instance;
  lgfx::Light_PWM      _light_instance;

public:
  LGFX(void)
  {
    { // SPI bus for display (HSPI)
      auto cfg = _bus_instance.config();
      cfg.spi_host   = HSPI_HOST;
      cfg.spi_mode   = 0;
      cfg.freq_write = 40000000;
      cfg.freq_read  = 16000000;
      cfg.spi_3wire  = true;
      cfg.use_lock   = true;
      cfg.dma_channel= 1;
      cfg.pin_sclk   = LCD_SCK;
      cfg.pin_mosi   = LCD_MOSI;
      cfg.pin_miso   = LCD_MISO;
      cfg.pin_dc     = LCD_DC;
      _bus_instance.config(cfg);
      _panel_instance.setBus(&_bus_instance);
    }
    { // Panel ILI9341
      auto cfg = _panel_instance.config();
      cfg.pin_cs      = LCD_CS;
      cfg.pin_rst     = LCD_RST;
      cfg.pin_busy    = -1;
      cfg.memory_width  = 240;
      cfg.memory_height = 320;
      cfg.panel_width   = 240;
      cfg.panel_height  = 320;
      cfg.offset_x      = 0;
      cfg.offset_y      = 0;
      cfg.offset_rotation = 0;
      cfg.dummy_read_pixel = 8;
      cfg.dummy_read_bits  = 1;
      cfg.readable    = true;
      cfg.invert      = false;
      cfg.rgb_order   = false;
      cfg.dlen_16bit  = false;
      cfg.bus_shared  = true;
      _panel_instance.config(cfg);
    }
    { // Backlight PWM
      auto cfg = _light_instance.config();
      cfg.pin_bl      = LCD_BL;
      cfg.invert      = false;
      cfg.freq        = 44100;
      cfg.pwm_channel = 7;
      _light_instance.config(cfg);
      _panel_instance.setLight(&_light_instance);
    }
    { // Touch XPT2046 (VSPI — separate SPI bus)
      auto cfg = _touch_instance.config();
      cfg.x_min        = TOUCH_X_MIN;
      cfg.x_max        = TOUCH_X_MAX;
      cfg.y_min        = TOUCH_Y_MIN;
      cfg.y_max        = TOUCH_Y_MAX;
      cfg.pin_int      = TOUCH_IRQ;
      cfg.bus_shared   = false;      // separate SPI bus
      cfg.offset_rotation = 0;      // adjust 0-7 if touch coords are wrong

      cfg.spi_host = VSPI_HOST;
      cfg.freq     = 1000000;
      cfg.pin_sclk = TOUCH_SCK;
      cfg.pin_mosi = TOUCH_MOSI;
      cfg.pin_miso = TOUCH_MISO;
      cfg.pin_cs   = TOUCH_CS;
      _touch_instance.config(cfg);
      _panel_instance.setTouch(&_touch_instance);
    }
    setPanel(&_panel_instance);
  }
};
