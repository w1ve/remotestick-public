// LVGL user interface (portrait 172 x 640, dark theme).
#pragma once
#include <stdbool.h>

void ui_init();
// The web page changed the radio path: go back to the startup page (its Connect button).
void ui_home();

// Documentation gallery: build one named screen with sample data so the web server can
// capture it as a BMP. Hold the display lock around ui_gallery_show(), the capture and
// ui_gallery_end(). Returns false for an unknown name (the active screen is unchanged).
bool ui_gallery_show(const char *name);
// Leave the sample data and show the normal startup page again.
void ui_gallery_end();
