// Relay station name check. See relayid.h.
#include "relayid.h"
#include <stdio.h>
#include <string.h>
#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_websocket_client.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "net_wifi.h"
#include "store.h"

static const char *TAG = "relayid";
static const uint32_t kWaitMs = 10000;
static const uint32_t kRetryMs = 15000;

struct Lookup {
    esp_websocket_client_handle_t ws;
    char key[40];
    char msg[384];
    size_t msg_len;
    volatile bool got;
    volatile bool denied;
    char account[32];
};

static uint32_t now_ms() { return (uint32_t)(esp_timer_get_time() / 1000); }

static void send_hello(Lookup *lk)
{
    cJSON *j = cJSON_CreateObject();
    cJSON_AddStringToObject(j, "t", "hello");
    cJSON_AddStringToObject(j, "role", "client");
    cJSON_AddStringToObject(j, "key", lk->key);
    cJSON_AddStringToObject(j, "agent", "RemoteStick/2.1");
    cJSON_AddNumberToObject(j, "proto", 0);
    char *s = cJSON_PrintUnformatted(j);
    cJSON_Delete(j);
    if (!s) return;
    if (lk->ws) esp_websocket_client_send_text(lk->ws, s, (int)strlen(s), pdMS_TO_TICKS(2000));
    cJSON_free(s);
}

static void ws_event(void *arg, esp_event_base_t, int32_t id, void *data)
{
    Lookup *lk = (Lookup *)arg;
    esp_websocket_event_data_t *d = (esp_websocket_event_data_t *)data;
    switch (id) {
    case WEBSOCKET_EVENT_CONNECTED:
        send_hello(lk);
        break;
    case WEBSOCKET_EVENT_DATA: {
        if (d->op_code != 1 && d->op_code != 0) break; // text or continuation
        if (d->payload_len <= 0 || d->payload_len >= (int)sizeof(lk->msg)) break;
        if (d->payload_offset == 0) lk->msg_len = 0;
        if (lk->msg_len + (size_t)d->data_len >= sizeof(lk->msg)) break;
        memcpy(lk->msg + lk->msg_len, d->data_ptr, (size_t)d->data_len);
        lk->msg_len += (size_t)d->data_len;
        if (lk->msg_len < (size_t)d->payload_len) break; // more pieces follow
        lk->msg[lk->msg_len] = 0;
        cJSON *j = cJSON_ParseWithLength(lk->msg, lk->msg_len);
        lk->msg_len = 0;
        if (!j) break;
        cJSON *t = cJSON_GetObjectItem(j, "t");
        if (cJSON_IsString(t) && !strcmp(t->valuestring, "welcome")) {
            cJSON *a = cJSON_GetObjectItem(j, "account");
            if (cJSON_IsString(a) && a->valuestring[0]) {
                strlcpy(lk->account, a->valuestring, sizeof(lk->account));
                lk->got = true;
            }
        } else if (cJSON_IsString(t) && !strcmp(t->valuestring, "denied")) {
            cJSON *r = cJSON_GetObjectItem(j, "reason");
            ESP_LOGW(TAG, "relay refused the name check: %s", cJSON_IsString(r) ? r->valuestring : "?");
            lk->denied = true;
        }
        cJSON_Delete(j);
        break;
    }
    default:
        break;
    }
}

// One login-only relay connection. The relay answers the hello with the account call.
static bool lookup_once(const char *host, const char *key)
{
    Lookup lk = {};
    lk.ws = nullptr;
    strlcpy(lk.key, key, sizeof(lk.key));
    char uri[128];
    snprintf(uri, sizeof(uri), "wss://%s/v0/client", host && host[0] ? host : RELAY_DEFAULT_HOST);
    esp_websocket_client_config_t cfg = {};
    cfg.uri = uri;
    cfg.crt_bundle_attach = esp_crt_bundle_attach;
    cfg.buffer_size = 1024;
    cfg.task_stack = 6144;
    cfg.network_timeout_ms = 8000;
    cfg.disable_auto_reconnect = true;
    lk.ws = esp_websocket_client_init(&cfg);
    if (!lk.ws) {
        ESP_LOGW(TAG, "no memory for the relay name check");
        return false;
    }
    esp_websocket_register_events(lk.ws, WEBSOCKET_EVENT_ANY, ws_event, &lk);
    ESP_LOGI(TAG, "checking the station name with the relay");
    if (esp_websocket_client_start(lk.ws) != ESP_OK) {
        esp_websocket_client_destroy(lk.ws);
        return false;
    }
    uint32_t t0 = now_ms();
    while (!lk.got && !lk.denied && (uint32_t)(now_ms() - t0) < kWaitMs) {
        if (strcmp(store_relay().key, lk.key) != 0) break; // key changed under us
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    bool ok = false;
    if (lk.got && strcmp(store_relay().key, lk.key) == 0) {
        ESP_LOGI(TAG, "relay station call for this key: %s", lk.account);
        store_station_account(lk.account, lk.key);
        ok = true;
    } else if (lk.denied) {
        ok = true; // bad or revoked key: wait for a new key, not a retry loop
    } else {
        ESP_LOGW(TAG, "relay name check did not finish");
    }
    esp_websocket_client_stop(lk.ws);
    esp_websocket_client_destroy(lk.ws);
    return ok;
}

static void relayid_task(void *)
{
    char done_host[64] = "";
    char done_key[40] = "";
    char tried_host[64] = "";
    char tried_key[40] = "";
    uint32_t retry_at = 0;
    for (;;) {
        RelayCfg rc = store_relay();
        if (!rc.use_relay || !rc.key[0] || !wifi_mgr_connected()) {
            vTaskDelay(pdMS_TO_TICKS(500));
            continue;
        }
        const char *host = rc.host[0] ? rc.host : RELAY_DEFAULT_HOST;
        bool done = strcmp(done_key, rc.key) == 0 && strcmp(done_host, host) == 0;
        if (!done) {
            // A new key or host: drop the old result and try it at once.
            if (strcmp(tried_key, rc.key) != 0 || strcmp(tried_host, host) != 0) {
                done_key[0] = 0;
                done_host[0] = 0;
                retry_at = 0;
            }
            if (!retry_at || (int32_t)(now_ms() - retry_at) >= 0) {
                strlcpy(tried_key, rc.key, sizeof(tried_key));
                strlcpy(tried_host, host, sizeof(tried_host));
                if (lookup_once(host, rc.key)) {
                    strlcpy(done_key, rc.key, sizeof(done_key));
                    strlcpy(done_host, host, sizeof(done_host));
                    retry_at = 0;
                } else {
                    retry_at = now_ms() + kRetryMs;
                }
            }
        }
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}

void relayid_start()
{
    xTaskCreatePinnedToCore(relayid_task, "relayid", 3584, nullptr, 3, nullptr, 0);
}
