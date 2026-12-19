// Battery gauge: Waveshare ESP32-S3-Touch-LCD-3.49 V2.
// BAT_ADC is GPIO4 (ADC1 channel 3): VBAT through a 200K / 100K divider (divide by 3).
// The ETA6098 charger has no status signal to the ESP32, so charging is inferred from
// a USB host connection or a rising battery voltage. No cell reads near zero; with no
// cell fitted, the charger holds the battery input at its end-of-charge voltage (about
// 4.2 V). A steady reading at or above 4.20 V with no cell activity reads as no
// battery. A cell reads below that ceiling, or drops from its peak after charge.
#include "battery.h"
#include "driver/usb_serial_jtag.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_log.h"
#include "esp_timer.h"

static const char *TAG = "battery";

static const adc_unit_t kUnit = ADC_UNIT_1;
static const adc_channel_t kChannel = ADC_CHANNEL_3; // GPIO4
static constexpr int kDivider = 3;
static constexpr int kNoBatteryMv = 2500;
static constexpr int kFullMv = 4200;        // charger end-of-charge voltage
static constexpr int kCeilingDropMv = 20;   // drop from peak that shows a cell
static constexpr int kSampleMs = 5000;
static constexpr int kHistLen = 24; // 120 seconds of 5 s samples

static adc_oneshot_unit_handle_t s_adc = nullptr;
static adc_cali_handle_t s_cali = nullptr;
static bool s_ready = false;
static BatteryState s_state = {};
static int64_t s_last_us = 0;
static bool s_have_sample = false;
static int s_hist[kHistLen];
static int s_hist_next = 0;
static int s_hist_count = 0;
static bool s_charging_latched = false;
static bool s_usb_on = false;      // debounced USB host connection
static int s_usb_off = 0;          // consecutive samples without a USB host
static bool s_batt_seen = false;   // evidence of a cell since power-on
static int s_filt_mv = 0;          // filtered cell voltage
static int s_peak_mv = 0;          // highest filtered cell voltage; 0 = no sample yet

static int percent_from_mv(int mv)
{
    // LiPo discharge curve (same fit used on the stick's sister boards).
    int pct = (int)((-(int64_t)mv * mv + 9016LL * mv - 19189000LL) / 10000LL);
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    return pct;
}

static bool read_cell_mv(int *cell_mv)
{
    if (!s_adc) return false;
    int sum = 0;
    int ok = 0;
    for (int i = 0; i < 8; i++) {
        int raw = 0;
        if (adc_oneshot_read(s_adc, kChannel, &raw) == ESP_OK) {
            sum += raw;
            ok++;
        }
    }
    if (!ok) return false;
    int raw = sum / ok;
    int pin_mv = 0;
    if (s_cali) {
        if (adc_cali_raw_to_voltage(s_cali, raw, &pin_mv) != ESP_OK) return false;
    } else {
        pin_mv = (raw * 3300 + 2047) / 4095; // fallback when eFuse calibration is absent
    }
    *cell_mv = pin_mv * kDivider;
    return true;
}

static int hist_ago(int samples)
{
    if (samples <= 0 || s_hist_count < samples) return -1;
    int idx = (s_hist_next - samples) % kHistLen;
    if (idx < 0) idx += kHistLen;
    return s_hist[idx];
}

static void clear_no_battery()
{
    s_state.present = false;
    s_state.charging = false;
    s_state.percent = 0;
    s_hist_count = 0;
    s_hist_next = 0;
    s_charging_latched = false;
}

static void sample_battery()
{
    int mv = 0;
    if (!read_cell_mv(&mv)) return;

    bool usb_host = usb_serial_jtag_is_connected();
    if (usb_host) {
        s_usb_on = true;
        s_usb_off = 0;
    } else if (s_usb_on && ++s_usb_off >= 2) {
        s_usb_on = false;
        s_usb_off = 0;
        s_charging_latched = false;
    }

    if (mv < kNoBatteryMv) {
        clear_no_battery();
        s_batt_seen = false;
        s_filt_mv = 0;
        s_peak_mv = 0;
        return;
    }

    if (s_peak_mv == 0) {
        s_filt_mv = mv;
        s_peak_mv = mv;
    } else {
        s_filt_mv = (3 * s_filt_mv + mv + 2) / 4;
        if (s_filt_mv > s_peak_mv) s_peak_mv = s_filt_mv;
    }

    // A cell reads below the charger ceiling or relaxes from the ceiling after its
    // charge ends. A missing cell stays pinned at the ceiling with no drop.
    if (s_filt_mv < kFullMv) s_batt_seen = true;
    if (s_filt_mv <= s_peak_mv - kCeilingDropMv) s_batt_seen = true;

    if (!s_batt_seen) {
        clear_no_battery();
        return;
    }

    int old30 = hist_ago(6);   // 30 s ago
    int old120 = hist_ago(24); // 120 s ago
    if (old30 > 0 && mv >= old30 + 12) s_charging_latched = true;
    if (old120 > 0 && mv >= old120 + 18) s_charging_latched = true;
    if (!s_usb_on) {
        if (old30 > 0 && mv <= old30 - 20) s_charging_latched = false;
        else if (old120 > 0 && mv <= old120 - 30) s_charging_latched = false;
    }

    s_state.present = true;
    s_state.percent = percent_from_mv(mv);
    s_state.charging = s_usb_on || s_charging_latched;

    s_hist[s_hist_next] = mv;
    s_hist_next = (s_hist_next + 1) % kHistLen;
    if (s_hist_count < kHistLen) s_hist_count++;
}

void battery_init()
{
    if (s_ready) return;
    adc_oneshot_unit_init_cfg_t unit_cfg = {};
    unit_cfg.unit_id = kUnit;
    if (adc_oneshot_new_unit(&unit_cfg, &s_adc) != ESP_OK) {
        ESP_LOGE(TAG, "battery ADC init failed");
        s_adc = nullptr;
        return;
    }
    adc_oneshot_chan_cfg_t chan_cfg = {};
    chan_cfg.atten = ADC_ATTEN_DB_12;
    chan_cfg.bitwidth = ADC_BITWIDTH_12;
    if (adc_oneshot_config_channel(s_adc, kChannel, &chan_cfg) != ESP_OK) {
        ESP_LOGE(TAG, "battery ADC channel config failed");
        adc_oneshot_del_unit(s_adc);
        s_adc = nullptr;
        return;
    }
    adc_cali_curve_fitting_config_t cali_cfg = {};
    cali_cfg.unit_id = kUnit;
    cali_cfg.chan = kChannel;
    cali_cfg.atten = ADC_ATTEN_DB_12;
    cali_cfg.bitwidth = ADC_BITWIDTH_12;
    if (adc_cali_create_scheme_curve_fitting(&cali_cfg, &s_cali) != ESP_OK) {
        s_cali = nullptr;
        ESP_LOGW(TAG, "battery ADC calibration unavailable");
    }
    s_ready = true;
}

const BatteryState &battery_get()
{
    if (!s_ready) return s_state;
    int64_t now = esp_timer_get_time();
    if (!s_have_sample || now - s_last_us >= (int64_t)kSampleMs * 1000) {
        s_last_us = now;
        s_have_sample = true;
        sample_battery();
    }
    return s_state;
}
