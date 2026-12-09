// AXS15231B QSPI panel + touch + LVGL 8 port. Native portrait 172 x 640.
#pragma once
#include <stdbool.h>

void display_init();
// Rotate the whole UI by 180 degrees (puts the UI top at the other end of the board).
void display_set_flip(bool flip);
// Switch LVGL between portrait (172 x 640) and landscape (640 x 172).
// Call with the display lock free or held (recursive). Build the next screen afterwards.
void display_set_landscape(bool land);
bool display_is_landscape();
bool display_lock(int timeout_ms = -1);
void display_unlock();
