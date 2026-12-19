// Wi-Fi station manager.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define WIFI_SCAN_MAX 12

struct WifiScanEntry {
    char ssid[33];
    int8_t rssi;
};

void wifi_mgr_init();
// (Re)connect using the given credentials. Empty ssid disconnects.
void wifi_mgr_connect(const char *ssid, const char *pass);
bool wifi_mgr_connected();
bool wifi_mgr_connecting();
const char *wifi_mgr_ip();     // "0.0.0.0" when not connected
int wifi_mgr_rssi();           // dBm, 0 when unknown
// Blocking scan (~2 s). Returns number of entries written to out.
int wifi_mgr_scan(WifiScanEntry *out, int max);
