#pragma once
// Minimal stand-in for ESPHome's logging header so the Mumble protocol
// sources (ported from dchote/esp32-mumble) build on plain ESP-IDF.
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#ifndef ESP_LOGCONFIG
#define ESP_LOGCONFIG(tag, ...) ESP_LOGI(tag, __VA_ARGS__)
#endif
