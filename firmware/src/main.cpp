// Remote.Radio RemoteStick
// Mumble voice client for the Waveshare ESP32-S3-Touch-LCD-3.49.
// Protocol stack ported from https://github.com/dchote/esp32-mumble (ESPHome) to plain ESP-IDF.
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "audio.h"
#include "battery.h"
#include "board.h"
#include "display.h"
#include "k4.h"
#include "mumble_app.h"
#include "net_wifi.h"
#include "relayid.h"
#include "store.h"
#include "ui.h"
#include "webcfg.h"
#include "imu.h"

static const char *TAG = "main";

extern "C" void app_main(void)
{
    ESP_LOGI(TAG, "Remote.Radio RemoteStick starting");
    if (board_reset_was_crash()) ESP_LOGW(TAG, "previous reset: %s", board_reset_reason());
    else ESP_LOGI(TAG, "previous reset: %s", board_reset_reason());
    store_init();
    store_fix_backlight_once();
    board_init();
    battery_init();

    const Settings &st = store_settings();
    display_init();
    display_set_flip(st.flip);

    if (!audio_init()) ESP_LOGE(TAG, "audio init failed");
    audio_set_volume(st.volume);
    audio_set_mic(store_mic().gain_db, store_mic().bass_db, store_mic().treble_db);

    wifi_mgr_init();
    if (st.wifi_ssid[0]) wifi_mgr_connect(st.wifi_ssid, st.wifi_pass);

    mumble_app_start();
    k4::start();
    k4::configure(store_radio().host, store_radio().port, store_radio().pass);
    imu_init();
    ui_init();
    webcfg_start(); // station setup page: http://<stick ip>/
    relayid_start(); // check the station name for the relay key at boot

    vTaskDelay(pdMS_TO_TICKS(150)); // let the first frame render before lighting the panel
    board_set_backlight(st.backlight);
    // "READY" in Morse comes from the UI once Wi-Fi and the boot-time Mumble reconnect settle
    ESP_LOGI(TAG, "ready, free heap %u (internal %u)", (unsigned)esp_get_free_heap_size(),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
}
