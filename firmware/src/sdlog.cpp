// Optional ADIF copy on the stick's MicroSD card (Waveshare ESP32-S3-Touch-LCD-3.49:
// SDMMC 1-bit, CLK 41, CMD 39, D0 40). The station sends the full record with ft8.logged.
#include "sdlog.h"
#include <stdio.h>
#include "driver/sdmmc_host.h"
#include "esp_log.h"
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"

static const char *TAG = "sdlog";
static const char *kPath = "/sdcard/rs-ft8.adi";
static bool s_mounted = false;

static bool mount_card()
{
    if (s_mounted) return true;
    // Try again on the next QSO: a card may be inserted after the station has been running.
    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    host.flags |= SDMMC_HOST_FLAG_1BIT;
    sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
    slot.width = 1;
    slot.clk = GPIO_NUM_41;
    slot.cmd = GPIO_NUM_39;
    slot.d0 = GPIO_NUM_40;
    slot.flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;
    esp_vfs_fat_mount_config_t cfg = {};
    cfg.format_if_mount_failed = false;
    cfg.max_files = 2;
    cfg.allocation_unit_size = 16 * 1024;
    sdmmc_card_t *card = nullptr;
    esp_err_t err = esp_vfs_fat_sdmmc_mount("/sdcard", &host, &slot, &cfg, &card);
    if (err != ESP_OK) {
        ESP_LOGI(TAG, "no SD card (%s), ADIF stays on the station", esp_err_to_name(err));
        return false;
    }
    s_mounted = true;
    ESP_LOGI(TAG, "SD card mounted, ADIF copy at %s", kPath);
    return true;
}

void sdlog_append(const char *record)
{
    if (!record || !record[0]) return;
    if (!mount_card()) return;
    bool fresh = true;
    FILE *f = fopen(kPath, "r");
    if (f) {
        fseek(f, 0, SEEK_END);
        fresh = ftell(f) == 0;
        fclose(f);
    }
    f = fopen(kPath, "a");
    if (!f) {
        ESP_LOGW(TAG, "cannot open %s", kPath);
        return;
    }
    if (fresh) {
        fputs("RemoteStick FT8 ADIF\n<ADIF_VER:5>3.1.4 <PROGRAMID:11>RemoteStick <EOH>\n", f);
    }
    fputs(record, f);
    fputc('\n', f);
    fclose(f);
}
