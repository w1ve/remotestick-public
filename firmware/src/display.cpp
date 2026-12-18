#include "display.h"
#include <string.h>
#include "config.h"
#include "board.h"
#include "board.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_heap_caps.h"
#include "esp_lcd_axs15231b.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "store.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lvgl.h"

static const char *TAG = "display";

#define LCD_HOST SPI3_HOST
#define CHUNK_ROWS 64
#define CHUNK_PIXELS (LCD_W * CHUNK_ROWS)
#define FRAME_PIXELS (LCD_W * LCD_H)

static SemaphoreHandle_t s_lvgl_mux = nullptr;
static SemaphoreHandle_t s_flush_sem = nullptr;
static uint16_t *s_dma_buf = nullptr;
static esp_lcd_panel_handle_t s_panel = nullptr;
static volatile bool s_flip = false;
static volatile bool s_blank = false; // screen off from the web page
static volatile bool s_land = false; // LVGL renders 640 x 172; flush rotates to the native 172 x 640
static lv_disp_drv_t s_drv;
static lv_disp_t *s_disp = nullptr;

static const axs15231b_lcd_init_cmd_t lcd_init_cmds[] = {
    {0x11, (uint8_t[]){0x00}, 0, 100},
    {0x29, (uint8_t[]){0x00}, 0, 100},
};

static bool on_trans_done(esp_lcd_panel_io_handle_t, esp_lcd_panel_io_event_data_t *, void *)
{
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(s_flush_sem, &woken);
    return woken == pdTRUE;
}

// LVGL renders the full 172x640 frame (full_refresh); push it to the panel in
// 64-row DMA chunks. When flipped, the frame is reversed pixel-by-pixel which
// is exactly a 180 degree rotation.
static void flush_cb(lv_disp_drv_t *drv, const lv_area_t *, lv_color_t *color_map)
{
    const uint16_t *src = (const uint16_t *)color_map;
    const int chunks = LCD_H / CHUNK_ROWS;
    xSemaphoreGive(s_flush_sem);
    for (int c = 0; c < chunks; c++) {
        xSemaphoreTake(s_flush_sem, portMAX_DELAY);
        if (s_land) {
            // Landscape frame is LCD_H (640) wide x LCD_W (172) tall.
            // Panel pixel (px, py):  normal -> L(x = py,        y = 171 - px)
            //                        flip   -> L(x = 639 - py,  y = px)
            uint16_t *d = s_dma_buf;
            for (int r = 0; r < CHUNK_ROWS; r++) {
                int py = c * CHUNK_ROWS + r;
                if (!s_flip) {
                    const uint16_t *s = src + (size_t)(LCD_W - 1) * LCD_H + py; // L(py, 171)
                    for (int px = 0; px < LCD_W; px++, s -= LCD_H) *d++ = *s;
                } else {
                    const uint16_t *s = src + (LCD_H - 1 - py); // L(639 - py, 0)
                    for (int px = 0; px < LCD_W; px++, s += LCD_H) *d++ = *s;
                }
            }
        } else if (s_flip) {
            const uint16_t *s = src + (size_t)(chunks - 1 - c) * CHUNK_PIXELS + CHUNK_PIXELS - 1;
            for (int i = 0; i < CHUNK_PIXELS; i++) s_dma_buf[i] = *s--;
        } else {
            memcpy(s_dma_buf, src + (size_t)c * CHUNK_PIXELS, CHUNK_PIXELS * 2);
        }
        esp_lcd_panel_draw_bitmap(s_panel, 0, c * CHUNK_ROWS, LCD_W, (c + 1) * CHUNK_ROWS, s_dma_buf);
    }
    xSemaphoreTake(s_flush_sem, portMAX_DELAY);
    lv_disp_flush_ready(drv);
}

void display_set_blank(bool on)
{
    if (on == s_blank) return;
    s_blank = on;
    board_set_backlight(on ? 0 : store_settings().backlight);
    ESP_LOGI(TAG, "screen %s", on ? "off" : "on");
}

bool display_is_blank() { return s_blank; }

static void touch_cb(lv_indev_drv_t *, lv_indev_data_t *data)
{
    static const uint8_t cmd[11] = {0xb5, 0xab, 0xa5, 0x5a, 0x0, 0x0, 0x0, 0x0e, 0x0, 0x0, 0x0};
    static uint32_t s_backoff_until = 0;
    static uint32_t s_err_count = 0;
    static lv_indev_state_t s_last_state = LV_INDEV_STATE_REL;
    static lv_point_t s_last_pt = {0, 0};
    uint32_t now = (uint32_t)(esp_timer_get_time() / 1000);
    // After a bus error give the controller a moment instead of hammering it.
    if ((int32_t)(now - s_backoff_until) < 0) {
        data->state = LV_INDEV_STATE_REL;
        return;
    }
    uint8_t buf[14] = {0};
    esp_err_t err = i2c_master_write_read_device(I2C_PORT_TOUCH, TOUCH_ADDR, cmd, sizeof(cmd), buf, sizeof(buf),
                                                 pdMS_TO_TICKS(50));
    if (err != ESP_OK) {
        s_err_count++;
        s_backoff_until = now + 100;
        if (s_err_count <= 5 || s_err_count % 100 == 0)
            ESP_LOGW(TAG, "touch read failed (%s), count %lu", esp_err_to_name(err), (unsigned long)s_err_count);
        // keep the last known state for this one sample so a drag is not cut short
        data->state = s_last_state;
        data->point = s_last_pt;
        s_last_state = LV_INDEV_STATE_REL;
        return;
    }
    if (s_blank) {
        // Screen off: the touch panel does not answer (it reads as noise), so a touch must not
        // press anything. The PTT key brings the screen back (see ptt_timer_cb in ui.cpp).
        data->state = LV_INDEV_STATE_REL;
        data->point = s_last_pt;
        s_last_state = LV_INDEV_STATE_REL;
        return;
    }
    if (buf[1] > 0 && buf[1] < 5) {
        int px = ((buf[2] & 0x0f) << 8) | buf[3];
        int py = ((buf[4] & 0x0f) << 8) | buf[5];
        if (px > LCD_H) px = LCD_H;
        if (py > LCD_W) py = LCD_W;
        // native panel coordinates (portrait, unflipped)
        int nx = py;
        int ny = LCD_H - px;
        if (nx > LCD_W - 1) nx = LCD_W - 1;
        if (ny > LCD_H - 1) ny = LCD_H - 1;
        if (nx < 0) nx = 0;
        if (ny < 0) ny = 0;
        int x, y;
        if (s_land) {
            // inverse of the flush mapping
            if (!s_flip) {
                x = ny;
                y = LCD_W - 1 - nx;
            } else {
                x = LCD_H - 1 - ny;
                y = nx;
            }
        } else if (s_flip) {
            x = LCD_W - 1 - nx;
            y = LCD_H - 1 - ny;
        } else {
            x = nx;
            y = ny;
        }
        data->point.x = x;
        data->point.y = y;
        data->state = LV_INDEV_STATE_PR;
    } else {
        data->state = LV_INDEV_STATE_REL;
    }
    s_last_state = data->state;
    s_last_pt = data->point;
}

static void tick_cb(void *) { lv_tick_inc(2); }

static void lvgl_task(void *)
{
    for (;;) {
        uint32_t d = 5;
        if (display_lock(-1)) {
            d = lv_timer_handler();
            display_unlock();
        }
        if (d > 30) d = 30;
        if (d < 5) d = 5;
        vTaskDelay(pdMS_TO_TICKS(d));
    }
}

bool display_lock(int timeout_ms)
{
    TickType_t t = timeout_ms < 0 ? portMAX_DELAY : pdMS_TO_TICKS(timeout_ms);
    return xSemaphoreTakeRecursive(s_lvgl_mux, t) == pdTRUE;
}

void display_unlock() { xSemaphoreGiveRecursive(s_lvgl_mux); }

void display_set_landscape(bool land)
{
    if (land == s_land) return;
    if (!display_lock(-1)) return;
    s_land = land;
    // Same pixel count either way, so the frame buffers are reused as they are.
    s_drv.hor_res = land ? LCD_H : LCD_W;
    s_drv.ver_res = land ? LCD_W : LCD_H;
    lv_disp_drv_update(s_disp, &s_drv);
    display_unlock();
}

bool display_is_landscape() { return s_land; }

static void put16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

// Draw the active LVGL screen into a PSRAM buffer, then write a 24-bit BMP
// (BGR rows, bottom-up) from it. LV_COLOR_16_SWAP only changes the bit layout
// of lv_color_t; the GET_R/G/B macros return the real channel values.
bool display_screenshot_bmp(uint8_t **out, size_t *out_len)
{
    if (!out || !out_len) return false;
    *out = nullptr;
    *out_len = 0;
    if (!display_lock(-1)) return false;

    lv_obj_t *scr = lv_scr_act();
    lv_img_cf_t cf = LV_IMG_CF_TRUE_COLOR;
    uint32_t need = lv_snapshot_buf_size_needed(scr, cf);
    void *pix = need ? heap_caps_malloc(need, MALLOC_CAP_SPIRAM) : nullptr;
    lv_img_dsc_t dsc = {};
    bool ok = pix && lv_snapshot_take_to_buf(scr, cf, &dsc, pix, need) == LV_RES_OK;
    int w = ok ? (int)dsc.header.w : 0;
    int h = ok ? (int)dsc.header.h : 0;
    display_unlock();
    if (!ok || w <= 0 || h <= 0) {
        if (pix) heap_caps_free(pix);
        ESP_LOGE(TAG, "screen snapshot failed (%dx%d)", w, h);
        return false;
    }

    size_t row = ((size_t)w * 3 + 3) & ~(size_t)3;
    size_t size = 54 + row * (size_t)h;
    uint8_t *bmp = (uint8_t *)heap_caps_malloc(size, MALLOC_CAP_SPIRAM);
    if (!bmp) {
        heap_caps_free(pix);
        ESP_LOGE(TAG, "BMP buffer allocation failed (%u bytes)", (unsigned)size);
        return false;
    }
    memset(bmp, 0, 54);
    bmp[0] = 'B';
    bmp[1] = 'M';
    put32(bmp + 2, (uint32_t)size);
    put32(bmp + 10, 54);
    put32(bmp + 14, 40);
    put32(bmp + 18, (uint32_t)w);
    put32(bmp + 22, (uint32_t)h);
    put16(bmp + 26, 1);
    put16(bmp + 28, 24);
    put32(bmp + 34, (uint32_t)(row * (size_t)h));
    put32(bmp + 38, 2835);
    put32(bmp + 42, 2835);
    const lv_color_t *px = (const lv_color_t *)pix;
    for (int y = 0; y < h; y++) {
        uint8_t *dst = bmp + 54 + (size_t)(h - 1 - y) * row;
        const lv_color_t *src = px + (size_t)y * (size_t)w;
        for (int x = 0; x < w; x++) {
            lv_color_t c = src[x];
            uint8_t r = LV_COLOR_GET_R(c), g = LV_COLOR_GET_G(c), b = LV_COLOR_GET_B(c);
            dst[x * 3 + 0] = (uint8_t)((b << 3) | (b >> 2));
            dst[x * 3 + 1] = (uint8_t)((g << 2) | (g >> 4));
            dst[x * 3 + 2] = (uint8_t)((r << 3) | (r >> 2));
        }
    }
    heap_caps_free(pix);
    *out = bmp;
    *out_len = size;
    return true;
}

void display_set_flip(bool flip)
{
    ESP_LOGI(TAG, "screen %s", flip ? "turned over (USB connector at the top)" : "normal (USB connector at the bottom)");
    s_flip = flip;
    if (display_lock(-1)) {
        lv_obj_invalidate(lv_scr_act());
        display_unlock();
    }
}

void display_init()
{
    s_flush_sem = xSemaphoreCreateBinary();
    s_lvgl_mux = xSemaphoreCreateRecursiveMutex();


    spi_bus_config_t bus = {};
    bus.data0_io_num = PIN_LCD_D0;
    bus.data1_io_num = PIN_LCD_D1;
    bus.sclk_io_num = PIN_LCD_CLK;
    bus.data2_io_num = PIN_LCD_D2;
    bus.data3_io_num = PIN_LCD_D3;
    bus.max_transfer_sz = CHUNK_PIXELS * 2;
    ESP_ERROR_CHECK(spi_bus_initialize(LCD_HOST, &bus, SPI_DMA_CH_AUTO));

    esp_lcd_panel_io_handle_t io = nullptr;
    esp_lcd_panel_io_spi_config_t ioc = {};
    ioc.cs_gpio_num = PIN_LCD_CS;
    ioc.dc_gpio_num = -1;
    ioc.spi_mode = 3;
    ioc.pclk_hz = 40 * 1000 * 1000;
    ioc.trans_queue_depth = 10;
    ioc.on_color_trans_done = on_trans_done;
    ioc.lcd_cmd_bits = 32;
    ioc.lcd_param_bits = 8;
    ioc.flags.quad_mode = true;
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)LCD_HOST, &ioc, &io));

    axs15231b_vendor_config_t vc = {};
    vc.flags.use_qspi_interface = 1;
    vc.init_cmds = lcd_init_cmds;
    vc.init_cmds_size = sizeof(lcd_init_cmds) / sizeof(lcd_init_cmds[0]);
    esp_lcd_panel_dev_config_t pc = {};
    pc.reset_gpio_num = -1;
    pc.rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB;
    pc.bits_per_pixel = 16;
    pc.vendor_config = &vc;
    ESP_ERROR_CHECK(esp_lcd_new_panel_axs15231b(io, &pc, &s_panel));

    gpio_config_t g = {};
    g.pin_bit_mask = 1ULL << PIN_LCD_RST;
    g.mode = GPIO_MODE_OUTPUT;
    g.pull_up_en = GPIO_PULLUP_ENABLE;
    gpio_config(&g);
    gpio_set_level((gpio_num_t)PIN_LCD_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(30));
    gpio_set_level((gpio_num_t)PIN_LCD_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(250));
    gpio_set_level((gpio_num_t)PIN_LCD_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(30));
    ESP_ERROR_CHECK(esp_lcd_panel_init(s_panel));

    lv_init();
    s_dma_buf = (uint16_t *)heap_caps_malloc(CHUNK_PIXELS * 2, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    lv_color_t *b1 = (lv_color_t *)heap_caps_malloc(FRAME_PIXELS * 2, MALLOC_CAP_SPIRAM);
    lv_color_t *b2 = (lv_color_t *)heap_caps_malloc(FRAME_PIXELS * 2, MALLOC_CAP_SPIRAM);
    assert(s_dma_buf && b1 && b2);

    static lv_disp_draw_buf_t draw_buf;
    lv_disp_draw_buf_init(&draw_buf, b1, b2, FRAME_PIXELS);
    lv_disp_drv_init(&s_drv);
    s_drv.hor_res = LCD_W;
    s_drv.ver_res = LCD_H;
    s_drv.flush_cb = flush_cb;
    s_drv.draw_buf = &draw_buf;
    s_drv.full_refresh = 1; // AXS15231B over QSPI needs whole-frame writes
    s_disp = lv_disp_drv_register(&s_drv);

    static lv_indev_drv_t idrv;
    lv_indev_drv_init(&idrv);
    idrv.type = LV_INDEV_TYPE_POINTER;
    idrv.read_cb = touch_cb;
    lv_indev_drv_register(&idrv);

    esp_timer_create_args_t ta = {};
    ta.callback = tick_cb;
    ta.name = "lv_tick";
    esp_timer_handle_t th;
    esp_timer_create(&ta, &th);
    esp_timer_start_periodic(th, 2000);

    xTaskCreatePinnedToCore(lvgl_task, "lvgl", 8192, nullptr, 4, nullptr, 0);
    ESP_LOGI(TAG, "display ready %dx%d", LCD_W, LCD_H);
}
