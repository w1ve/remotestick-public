// Board bring-up: I2C buses, TCA9554 IO expander, backlight, BOOT button.
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "driver/i2c.h"

#define I2C_PORT_SYS I2C_NUM_0   // codecs, TCA9554, RTC, IMU (legacy driver; es8311/es7210 need it)
#define I2C_PORT_TOUCH I2C_NUM_1 // AXS15231B touch

void board_init();
void board_set_pa(bool on);              // speaker amplifier enable
void board_set_backlight(uint8_t level); // 0..255
bool board_boot_button_pressed();
// Why the chip last reset ("power-on", "panic", "task watchdog", "brownout", ...).
const char *board_reset_reason();
bool board_reset_was_crash();
