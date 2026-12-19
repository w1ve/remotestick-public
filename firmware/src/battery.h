// Battery voltage and charge state from the board's BAT_ADC input (GPIO4, VBAT / 3).
#pragma once
#include <stdbool.h>
#include <stdint.h>

struct BatteryState {
    bool present;     // false when no battery is connected (BAT_ADC near zero, or
                      // pinned at the charger ceiling with no cell activity)
    bool charging;    // true while charging or on USB data power
    int percent;      // 0..100 when a battery is present
};

// Configure ADC1 channel 3 (GPIO4) for the battery divider.
void battery_init();

// Latest battery state. Samples the ADC at most once every 5 seconds and returns
// the cached result between samples.
const BatteryState &battery_get();
