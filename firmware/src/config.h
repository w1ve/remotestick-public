// Remote.Radio RemoteStick - board and app configuration
// Target: Waveshare ESP32-S3-Touch-LCD-3.49 (172x640 AXS15231B QSPI panel, portrait)
#pragma once

#define APP_TITLE_TOP "Remote.Radio"
#define APP_TITLE_MAIN "RemoteStick"

// ---- Display (native portrait 172 x 640) ----
#define LCD_W 172
#define LCD_H 640
#define PIN_LCD_CS 9
#define PIN_LCD_CLK 10
#define PIN_LCD_D0 11
#define PIN_LCD_D1 12
#define PIN_LCD_D2 13
#define PIN_LCD_D3 14
// Board V2 (Rev1.1, sold since June 2026): the backlight PWM is GPIO42 (active low) with an
// enable on TCA9554 EXIO1, and the panel reset is EXIO5. (V1 had BL on GPIO8 and RST on 21;
// on V2 those are the expander interrupt and the panel's TE output: inputs, left alone.)
#define PIN_LCD_BL 42
#define TCA_PIN_BL_EN 1
#define PIN_LCD_RST 21 // resets this panel (the expander's EXIO5 did not: black screen)

// ---- I2C ----
#define PIN_I2C_SDA 47 // codec(0x18,0x40) TCA9554(0x20) RTC IMU
#define PIN_I2C_SCL 48
#define PIN_TOUCH_SDA 17 // AXS15231B touch @0x3B (separate bus)
#define PIN_TOUCH_SCL 18
#define TOUCH_ADDR 0x3B
#define TCA9554_ADDR 0x20
#define TCA_PIN_PA 7 // speaker amplifier enable (EXIO7, HIGH = on)

// ---- I2S audio (ES8311 speaker codec + ES7210 dual-mic ADC) ----
#define PIN_I2S_MCLK 7
#define PIN_I2S_BCLK 15
#define PIN_I2S_WS 46
#define PIN_I2S_DIN 6  // mic data in
#define PIN_I2S_DOUT 45 // speaker data out
#define AUDIO_RATE 16000
#define AUDIO_FRAME 320 // 20 ms @ 16 kHz

// ---- Buttons ----
#define PIN_BOOT_BTN 0 // BOOT button doubles as push-to-talk

// ---- Limits ----
#define MAX_SERVERS 8
