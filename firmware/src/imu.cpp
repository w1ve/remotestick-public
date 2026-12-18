// QMI8658 accelerometer. See imu.h.
#include "imu.h"
#include "board.h"
#include "driver/i2c.h"
#include "esp_log.h"

static const char *TAG = "imu";
static const uint8_t ADDR = 0x6B;
static bool s_ok = false;

static bool wr(uint8_t reg, uint8_t v)
{
    uint8_t b[2] = {reg, v};
    return i2c_master_write_to_device(I2C_PORT_SYS, ADDR, b, 2, pdMS_TO_TICKS(30)) == ESP_OK;
}

static bool rd(uint8_t reg, uint8_t *out, size_t n)
{
    return i2c_master_write_read_device(I2C_PORT_SYS, ADDR, &reg, 1, out, n, pdMS_TO_TICKS(30)) == ESP_OK;
}

bool imu_init()
{
    uint8_t who = 0;
    if (!rd(0x00, &who, 1) || who != 0x05) {
        ESP_LOGW(TAG, "QMI8658 not found (WHO_AM_I 0x%02x)", who);
        return false;
    }
    // CTRL1: register address auto-increment, little endian
    // CTRL2: accelerometer +-2 g, ~250 Hz
    // CTRL7: accelerometer on, gyroscope off
    s_ok = wr(0x02, 0x40) && wr(0x03, 0x05) && wr(0x08, 0x01);
    ESP_LOGI(TAG, "QMI8658 %s", s_ok ? "ready" : "did not take its settings");
    return s_ok;
}

bool imu_read(float *ax, float *ay, float *az)
{
    if (!s_ok) return false;
    uint8_t b[6];
    if (!rd(0x35, b, 6)) return false; // AX_L .. AZ_H
    const float k = 1.0f / 16384.0f;   // +-2 g full scale
    *ax = (int16_t)(b[0] | (b[1] << 8)) * k;
    *ay = (int16_t)(b[2] | (b[3] << 8)) * k;
    *az = (int16_t)(b[4] | (b[5] << 8)) * k;
    return true;
}
