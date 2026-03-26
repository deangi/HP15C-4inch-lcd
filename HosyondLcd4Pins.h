// Hosyond "yellow board" ESP32 but with 4" LCD 480x320 display
// Dean Gienger, March 25, 2026

// LCD
#define LCD_CS_PIN (15)
#define LCD_CD_PIN (2)
#define LCD_CK_PIN (14)
#define LCD_WR_PIN (13)
#define LCD_RD_PIN (12)
#define LCD_BACKLIGHT_PIN (27)

// RESISTIVE TOUCH
#define TOUCH_CK_PIN (14)
#define TOUCH_CS_PIN (33)
#define TOUCH_WR_PIN (13)
#define TOUCH_RD_PIN (12)
#define TOUCH_INTERRUPT_PIN (36)

// RGB LED
#define RGBLED_RED_PIN (22)
#define RGBLED_GREEN_PIN (16)
#define RGBLED_BLUE_PIN (17)

// Micro SD Card
#define SD_CK_PIN (18)
#define SD_CS_PIN (5)
#define SD_WR_PIN (23)
#define SD_RD_PIN (19)

// audio output
#define AUDIO_EN_PIN (4)
#define AUDIO_DAC_PIN (26)

// input / boot more button
#define BOOT_BUTTON_PIN (0)

// Serial Port
#define SERIAL_RXD_PIN (3)
#define SERIAL_TXD_PIN (1)

// battery
#define BATT_ATC_PIN (34)

// SPI Peripheral connector
// 21=CS, 18=CK, 19=RD, 23=WR

// I2C connector
// 25=CK, 32=DATA
