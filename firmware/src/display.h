// AXS15231B QSPI panel + touch + LVGL 8 port. Native portrait 172 x 640.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

void display_init();
// Screen off (backlight 0) to save battery, set from the web page. The next touch on the screen
// turns it back on and does not reach the UI.
void display_set_blank(bool on);
bool display_is_blank();
// Rotate the whole UI by 180 degrees (puts the UI top at the other end of the board).
void display_set_flip(bool flip);
// Switch LVGL between portrait (172 x 640) and landscape (640 x 172).
// Call with the display lock free or held (recursive). Build the next screen afterwards.
void display_set_landscape(bool land);
bool display_is_landscape();
bool display_lock(int timeout_ms = -1);
void display_unlock();

// Capture the active screen as a 24-bit RGB BMP (172 x 640 or 640 x 172).
// The buffer comes from PSRAM. Free it with heap_caps_free(). Returns false when memory is low.
// Call with the display lock free or held (recursive).
bool display_screenshot_bmp(uint8_t **out, size_t *out_len);
