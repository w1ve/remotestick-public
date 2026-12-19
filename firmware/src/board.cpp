#include "board.h"
#include "config.h"
#include "esp_log.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "esp_system.h"
#include "hal/i2c_ll.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "board";
static uint8_t s_tca_out = 0x00;
static uint8_t s_tca_cfg = 0xFF; // all inputs at reset

static void i2c_bus(i2c_port_t port, int sda, int scl, uint32_t hz)
{
    i2c_config_t c = {};
    c.mode = I2C_MODE_MASTER;
    c.sda_io_num = sda;
    c.scl_io_num = scl;
    c.sda_pullup_en = GPIO_PULLUP_ENABLE;
    c.scl_pullup_en = GPIO_PULLUP_ENABLE;
    c.master.clk_speed = hz;
    ESP_ERROR_CHECK(i2c_param_config(port, &c));
    ESP_ERROR_CHECK(i2c_driver_install(port, I2C_MODE_MASTER, 0, 0, 0));
    // Longest hardware bus timeout. The AXS15231B touch controller clock-stretches;
    // with the short default the controller timed out mid-read, and the legacy
    // driver's FSM reset then left the I2C interrupt firing -> interrupt watchdog reset.
    esp_err_t e = i2c_set_timeout(port, I2C_LL_MAX_TIMEOUT);
    if (e != ESP_OK) ESP_LOGW(TAG, "i2c_set_timeout(%d) failed: %s", (int)port, esp_err_to_name(e));
}

static esp_err_t tca_write(uint8_t reg, uint8_t val)
{
    uint8_t b[2] = {reg, val};
    esp_err_t err = ESP_FAIL;
    // The first transaction after power-up occasionally NAKs; retry.
    for (int i = 0; i < 5 && err != ESP_OK; i++) {
        err = i2c_master_write_to_device(I2C_PORT_SYS, TCA9554_ADDR, b, 2, pdMS_TO_TICKS(50));
        if (err != ESP_OK) vTaskDelay(pdMS_TO_TICKS(10));
    }
    return err;
}

static void tca_set_pin(int pin, bool level)
{
    s_tca_cfg &= ~(1u << pin); // output
    if (level) s_tca_out |= (1u << pin);
    else s_tca_out &= ~(1u << pin);
    tca_write(0x01, s_tca_out);
    tca_write(0x03, s_tca_cfg);
}

void board_set_pa(bool on) { tca_set_pin(TCA_PIN_PA, on); }


void board_set_backlight(uint8_t level)
{
    // GPIO42 brightness PWM, active low (duty 0 = brightest). Level 0 turns the backlight off
    // (the web page offers it to save battery; a touch on the screen brings it back). Any other
    // low setting stays readable: a dark screen cannot be turned back up.
    if (level != 0 && level < 64) level = 64;
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1, 255 - level);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1);
}

bool board_boot_button_pressed() { return gpio_get_level((gpio_num_t)PIN_BOOT_BTN) == 0; }

const char *board_reset_reason()
{
    switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "power-on";
    case ESP_RST_EXT: return "external pin";
    case ESP_RST_SW: return "software restart";
    case ESP_RST_PANIC: return "crash (panic)";
    case ESP_RST_INT_WDT: return "interrupt watchdog";
    case ESP_RST_TASK_WDT: return "task watchdog";
    case ESP_RST_WDT: return "watchdog";
    case ESP_RST_DEEPSLEEP: return "deep sleep wake";
    case ESP_RST_BROWNOUT: return "brownout (supply dip)";
    case ESP_RST_SDIO: return "SDIO";
    case ESP_RST_USB: return "USB";
    case ESP_RST_JTAG: return "JTAG";
    default: return "unknown";
    }
}

bool board_reset_was_crash()
{
    esp_reset_reason_t r = esp_reset_reason();
    return r == ESP_RST_PANIC || r == ESP_RST_INT_WDT || r == ESP_RST_TASK_WDT || r == ESP_RST_WDT ||
           r == ESP_RST_BROWNOUT;
}

void board_init()
{
    i2c_bus(I2C_PORT_SYS, PIN_I2C_SDA, PIN_I2C_SCL, 100000);
    i2c_bus(I2C_PORT_TOUCH, PIN_TOUCH_SDA, PIN_TOUCH_SCL, 300000); // Waveshare's demo uses 300 kHz
    vTaskDelay(pdMS_TO_TICKS(50));

    // Read current TCA9554 state so we do not disturb the power latch (EXIO6)
    uint8_t reg = 0x01;
    i2c_master_write_read_device(I2C_PORT_SYS, TCA9554_ADDR, &reg, 1, &s_tca_out, 1, pdMS_TO_TICKS(50));
    reg = 0x03;
    i2c_master_write_read_device(I2C_PORT_SYS, TCA9554_ADDR, &reg, 1, &s_tca_cfg, 1, pdMS_TO_TICKS(50));
    tca_set_pin(6, true); // keep battery power latch on
    board_set_pa(true);
    tca_set_pin(TCA_PIN_BL_EN, true); // backlight enable; brightness is the PWM below
    ESP_LOGI(TAG, "TCA9554 out=0x%02x cfg=0x%02x", s_tca_out, s_tca_cfg);

    ledc_timer_config_t t = {};
    t.speed_mode = LEDC_LOW_SPEED_MODE;
    t.duty_resolution = LEDC_TIMER_8_BIT;
    t.timer_num = LEDC_TIMER_3;
    t.freq_hz = 50000;
    t.clk_cfg = LEDC_AUTO_CLK;
    ledc_timer_config(&t);
    ledc_channel_config_t ch = {};
    ch.gpio_num = PIN_LCD_BL;
    ch.speed_mode = LEDC_LOW_SPEED_MODE;
    ch.channel = LEDC_CHANNEL_1;
    ch.timer_sel = LEDC_TIMER_3;
    ch.duty = 255; // dark until the first frame is drawn
    ledc_channel_config(&ch);

    gpio_config_t g = {};
    g.pin_bit_mask = 1ULL << PIN_BOOT_BTN;
    g.mode = GPIO_MODE_INPUT;
    g.pull_up_en = GPIO_PULLUP_ENABLE;
    gpio_config(&g);
}
