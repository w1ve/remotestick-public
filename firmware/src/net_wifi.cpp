#include "net_wifi.h"
#include <string.h>
#include <stdio.h>
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esphome/components/network/util.h"

static const char *TAG = "wifi";
static volatile bool s_connected = false;
static volatile bool s_connecting = false;
static volatile bool s_want = false;
static char s_ip[16] = "0.0.0.0";
static esp_netif_t *s_netif = nullptr;
static int s_retry = 0;
static volatile bool s_scanning = false;

namespace esphome {
namespace network {
bool is_connected() { return s_connected; }
} // namespace network
} // namespace esphome

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        s_connected = false;
        strcpy(s_ip, "0.0.0.0");
        if (s_want && !s_scanning) {
            s_connecting = true;
            s_retry++;
            esp_wifi_connect(); // driver itself paces association attempts
        } else {
            s_connecting = false;
        }
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        if (s_want) esp_wifi_connect();
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *e = (ip_event_got_ip_t *)data;
        snprintf(s_ip, sizeof(s_ip), IPSTR, IP2STR(&e->ip_info.ip));
        s_connected = true;
        s_connecting = false;
        s_retry = 0;
        ESP_LOGI(TAG, "got ip %s", s_ip);
        esp_wifi_set_ps(WIFI_PS_NONE); // modem sleep hurts realtime voice
    }
}

void wifi_mgr_init()
{
    esp_netif_init();
    esp_event_loop_create_default();
    s_netif = esp_netif_create_default_wifi_sta();
    esp_netif_set_hostname(s_netif, "RemoteStick"); // shown in the router's client list
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event, nullptr);
    esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, nullptr);
    esp_wifi_set_mode(WIFI_MODE_STA);
    esp_wifi_start();
}

void wifi_mgr_connect(const char *ssid, const char *pass)
{
    if (!ssid || !ssid[0]) {
        s_want = false;
        s_connecting = false;
        esp_wifi_disconnect();
        return;
    }
    wifi_config_t wc = {};
    strlcpy((char *)wc.sta.ssid, ssid, sizeof(wc.sta.ssid));
    strlcpy((char *)wc.sta.password, pass ? pass : "", sizeof(wc.sta.password));
    wc.sta.threshold.authmode = (pass && pass[0]) ? WIFI_AUTH_WPA_PSK : WIFI_AUTH_OPEN;
    wc.sta.pmf_cfg.capable = true;
    s_want = true;
    s_connecting = true;
    s_retry = 0;
    esp_wifi_disconnect();
    esp_wifi_set_config(WIFI_IF_STA, &wc);
    esp_wifi_connect();
    ESP_LOGI(TAG, "connecting to '%s'", ssid);
}

bool wifi_mgr_connected() { return s_connected; }
bool wifi_mgr_connecting() { return s_connecting && !s_connected; }
const char *wifi_mgr_ip() { return s_ip; }

int wifi_mgr_rssi()
{
    wifi_ap_record_t ap;
    if (s_connected && esp_wifi_sta_get_ap_info(&ap) == ESP_OK) return ap.rssi;
    return 0;
}

int wifi_mgr_scan(WifiScanEntry *out, int max)
{
    wifi_scan_config_t sc = {};
    // A scan cannot run while the station is busy (re)connecting: pause it.
    bool paused = false;
    if (!s_connected) {
        s_scanning = true;
        paused = true;
        esp_wifi_disconnect();
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    esp_err_t err = esp_wifi_scan_start(&sc, true);
    if (paused) {
        s_scanning = false;
        if (s_want) esp_wifi_connect();
    }
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "scan failed: %s", esp_err_to_name(err));
        return 0;
    }
    uint16_t n = 0;
    esp_wifi_scan_get_ap_num(&n);
    if (n > 20) n = 20;
    wifi_ap_record_t recs[20];
    esp_wifi_scan_get_ap_records(&n, recs);
    int cnt = 0;
    for (int i = 0; i < n && cnt < max; i++) {
        if (!recs[i].ssid[0]) continue;
        bool dup = false;
        for (int j = 0; j < cnt; j++)
            if (!strcmp(out[j].ssid, (const char *)recs[i].ssid)) dup = true;
        if (dup) continue;
        strlcpy(out[cnt].ssid, (const char *)recs[i].ssid, sizeof(out[cnt].ssid));
        out[cnt].rssi = recs[i].rssi;
        cnt++;
    }
    ESP_LOGI(TAG, "scan done: %u APs, %d listed", (unsigned)n, cnt);
    return cnt;
}
