// Remote.Radio RemoteStick - user interface
// Portrait 172 x 640, modern dark theme (Tauri-style neutral surfaces + violet accent).
#include "ui.h"
#include <functional>
#include <string>
#include <string.h>
#include <stdio.h>
#include "lvgl.h"
#include "config.h"
#include "store.h"
#include "audio.h"
#include "battery.h"
#include "board.h"
#include "display.h"
#include "net_wifi.h"
#include "mumble_app.h"
#include "k4.h"
#include "rsp.h"
#include "imu.h"
#include "images.h"
#include <math.h>
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// ---------------------------------------------------------------- theme
#define C_BG lv_color_hex(0x0B0D12)
#define C_SURF lv_color_hex(0x151922)
#define C_SURF2 lv_color_hex(0x1D222D)
#define C_BORDER lv_color_hex(0x272D3A)
#define C_TEXT lv_color_hex(0xE7E9EF)
#define C_MUTED lv_color_hex(0x8A93A6)
#define C_ACCENT lv_color_hex(0x7C5CFF)
#define C_ACCENT2 lv_color_hex(0x4F8CFF)
#define C_OK lv_color_hex(0x22C55E)
#define C_WARN lv_color_hex(0xF59E0B)
#define C_DANGER lv_color_hex(0xEF4444)

#define PAD 8
#define CW (LCD_W - 2 * PAD) // content width 156

static lv_style_t st_card, st_btn, st_btn_pr, st_btn_accent, st_btn_danger, st_chip, st_btn_off, st_lbl_off;

static void styles_init()
{
    lv_style_init(&st_card);
    lv_style_set_bg_color(&st_card, C_SURF);
    lv_style_set_bg_opa(&st_card, LV_OPA_COVER);
    lv_style_set_border_color(&st_card, C_BORDER);
    lv_style_set_border_width(&st_card, 1);
    lv_style_set_radius(&st_card, 12);
    lv_style_set_pad_all(&st_card, 10);
    lv_style_set_shadow_width(&st_card, 0);

    lv_style_init(&st_btn);
    lv_style_set_bg_color(&st_btn, C_SURF2);
    lv_style_set_bg_opa(&st_btn, LV_OPA_COVER);
    lv_style_set_border_color(&st_btn, C_BORDER);
    lv_style_set_border_width(&st_btn, 1);
    lv_style_set_radius(&st_btn, 10);
    lv_style_set_shadow_width(&st_btn, 0);
    lv_style_set_text_color(&st_btn, C_TEXT);
    lv_style_set_text_font(&st_btn, &lv_font_montserrat_14);

    lv_style_init(&st_btn_pr);
    lv_style_set_bg_color(&st_btn_pr, lv_color_hex(0x2A3140));

    lv_style_init(&st_btn_accent);
    lv_style_set_bg_color(&st_btn_accent, C_ACCENT);
    lv_style_set_bg_grad_color(&st_btn_accent, C_ACCENT2);
    lv_style_set_bg_grad_dir(&st_btn_accent, LV_GRAD_DIR_HOR);
    lv_style_set_border_width(&st_btn_accent, 0);

    lv_style_init(&st_btn_danger);
    lv_style_set_bg_color(&st_btn_danger, lv_color_hex(0x3A1518));
    lv_style_set_border_color(&st_btn_danger, lv_color_hex(0x5C1F24));
    lv_style_set_text_color(&st_btn_danger, lv_color_hex(0xFCA5A5));

    lv_style_init(&st_chip);
    lv_style_set_bg_color(&st_chip, C_SURF2);
    lv_style_set_bg_opa(&st_chip, LV_OPA_COVER);
    lv_style_set_radius(&st_chip, LV_RADIUS_CIRCLE);
    lv_style_set_pad_hor(&st_chip, 8);
    lv_style_set_pad_ver(&st_chip, 4);
    lv_style_set_border_width(&st_chip, 1);
    lv_style_set_border_color(&st_chip, C_BORDER);

    // Greyed-out look for disabled buttons and their labels.
    lv_style_init(&st_btn_off);
    lv_style_set_bg_color(&st_btn_off, C_SURF);
    lv_style_set_bg_opa(&st_btn_off, LV_OPA_COVER);
    lv_style_set_bg_grad_color(&st_btn_off, C_SURF);
    lv_style_set_bg_grad_dir(&st_btn_off, LV_GRAD_DIR_NONE);
    lv_style_set_border_color(&st_btn_off, C_BORDER);
    lv_style_set_border_width(&st_btn_off, 1);
    lv_style_set_shadow_width(&st_btn_off, 0);
    lv_style_init(&st_lbl_off);
    lv_style_set_text_color(&st_lbl_off, lv_color_hex(0x5B6375));
}

// ---------------------------------------------------------------- helpers
static void set_text(lv_obj_t *l, const char *t)
{
    if (!l) return;
    const char *cur = lv_label_get_text(l);
    if (!cur || strcmp(cur, t) != 0) lv_label_set_text(l, t);
}

static lv_obj_t *mk_label(lv_obj_t *p, const char *t, const lv_font_t *f, lv_color_t c)
{
    lv_obj_t *l = lv_label_create(p);
    lv_label_set_text(l, t);
    lv_obj_set_style_text_font(l, f, 0);
    lv_obj_set_style_text_color(l, c, 0);
    return l;
}

static lv_obj_t *mk_box(lv_obj_t *p, lv_flex_flow_t flow)
{
    lv_obj_t *o = lv_obj_create(p);
    lv_obj_remove_style_all(o);
    lv_obj_set_flex_flow(o, flow);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(o, LV_PCT(100), LV_SIZE_CONTENT);
    return o;
}

static void mk_spacer(lv_obj_t *p, int h)
{
    lv_obj_t *o = lv_obj_create(p);
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, 1, h);
}

static lv_obj_t *mk_card(lv_obj_t *p)
{
    lv_obj_t *o = lv_obj_create(p);
    lv_obj_remove_style_all(o);
    lv_obj_add_style(o, &st_card, 0);
    lv_obj_set_width(o, LV_PCT(100));
    lv_obj_set_height(o, LV_SIZE_CONTENT);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(o, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(o, 4, 0);
    return o;
}

enum BtnKind { BTN_NORMAL, BTN_ACCENT, BTN_DANGER };

static lv_obj_t *mk_btn(lv_obj_t *p, const char *txt, lv_event_cb_t cb, void *ud = nullptr, BtnKind k = BTN_NORMAL,
                        lv_coord_t w = LV_PCT(100), lv_coord_t h = 40)
{
    lv_obj_t *b = lv_btn_create(p);
    lv_obj_remove_style_all(b);
    lv_obj_add_style(b, &st_btn, 0);
    if (k == BTN_ACCENT) lv_obj_add_style(b, &st_btn_accent, 0);
    if (k == BTN_DANGER) lv_obj_add_style(b, &st_btn_danger, 0);
    lv_obj_add_style(b, &st_btn_pr, LV_STATE_PRESSED);
    lv_obj_set_size(b, w, h);
    if (cb) lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, ud);
    if (txt) {
        lv_obj_t *l = lv_label_create(b);
        lv_label_set_text(l, txt);
        lv_obj_center(l);
    }
    return b;
}

// Segment-style toggle button: violet when LV_STATE_CHECKED.
static lv_obj_t *mk_seg(lv_obj_t *p, const char *t, lv_event_cb_t cb, lv_coord_t wdt, lv_coord_t h)
{
    lv_obj_t *b = mk_btn(p, t, cb, nullptr, BTN_NORMAL, wdt, h);
    lv_obj_set_style_bg_color(b, lv_color_hex(0x2B2350), LV_STATE_CHECKED);
    lv_obj_set_style_border_color(b, C_ACCENT, LV_STATE_CHECKED);
    return b;
}

static lv_obj_t *mk_screen()
{
    lv_obj_t *s = lv_obj_create(nullptr);
    lv_obj_set_style_bg_color(s, C_BG, 0);
    lv_obj_set_style_bg_opa(s, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(s, PAD, 0);
    lv_obj_set_style_pad_row(s, 8, 0);
    lv_obj_set_flex_flow(s, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_text_color(s, C_TEXT, 0);
    lv_obj_set_scrollbar_mode(s, LV_SCROLLBAR_MODE_OFF);
    return s;
}

// Header bar: [back] Title [right button]
static lv_obj_t *mk_header(lv_obj_t *scr, const char *title, lv_event_cb_t back_cb, const char *right_sym = nullptr,
                           lv_event_cb_t right_cb = nullptr)
{
    lv_obj_t *h = mk_box(scr, LV_FLEX_FLOW_ROW);
    lv_obj_set_height(h, 40);
    lv_obj_set_flex_align(h, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    if (back_cb) mk_btn(h, LV_SYMBOL_LEFT, back_cb, nullptr, BTN_NORMAL, 40, 36);
    lv_obj_t *t = mk_label(h, title, &lv_font_montserrat_16, C_TEXT);
    lv_obj_set_flex_grow(t, 1);
    lv_obj_set_style_pad_left(t, 8, 0);
    lv_label_set_long_mode(t, LV_LABEL_LONG_DOT);
    if (right_sym) mk_btn(h, right_sym, right_cb, nullptr, BTN_NORMAL, 40, 36);
    return h;
}

static lv_obj_t *mk_section(lv_obj_t *p, const char *t)
{
    lv_obj_t *l = mk_label(p, t, &lv_font_montserrat_12, C_MUTED);
    lv_obj_set_style_text_letter_space(l, 1, 0);
    lv_obj_set_style_pad_top(l, 4, 0);
    return l;
}

static bool s_instant = false; // next screen load without animation (orientation change)

static void go(lv_obj_t *scr)
{
    if (s_instant) {
        s_instant = false;
        lv_scr_load_anim(scr, LV_SCR_LOAD_ANIM_NONE, 0, 0, true);
    } else {
        lv_scr_load_anim(scr, LV_SCR_LOAD_ANIM_FADE_ON, 120, 0, true);
    }
}

// ---------------------------------------------------------------- popup roller control
// Compact pill button that opens a five-row touch roller. The value label on the
// button follows the selected roller row. The roller opens to the left of its
// trigger and is clamped inside the screen edges.
struct RollerCtl {
    lv_obj_t *btn = nullptr;
    lv_obj_t *lbl = nullptr;
    lv_obj_t *pop = nullptr;
    lv_obj_t *roller = nullptr;
    int min = 0, max = 0, step = 1, val = 0;
    int scale = 1;
    const char *prefix = "";
    const char *suffix = "";
    bool show_sign = false;
    bool arrows_btn = false;
    bool updating = false;
    bool suppress_click = false;
    int opt_min = 0, opt_max = 0; // option bounds in the current popup list
    int window = 0;               // max rows in the popup list (0 = full range)
    std::function<void(int, char *, size_t)> fmt_fn;
    std::function<void(int)> on_change;
    std::function<void()> on_release;
    std::function<void()> on_long;
};

static void roller_fmt(const RollerCtl *c, int v, char *buf, size_t n)
{
    if (c->fmt_fn) {
        c->fmt_fn(v, buf, n);
        return;
    }
    int d = v * c->scale;
    if (c->show_sign) snprintf(buf, n, "%s%+d%s", c->prefix, d, c->suffix);
    else snprintf(buf, n, "%s%d%s", c->prefix, d, c->suffix);
}

static std::string roller_options(const RollerCtl *c)
{
    std::string s;
    char b[32];
    int count = (c->opt_max - c->opt_min) / c->step + 1;
    if (count > 0) s.reserve((size_t)count * 10);
    for (int v = c->opt_min; v <= c->opt_max; v += c->step) {
        roller_fmt(c, v, b, sizeof(b));
        if (!s.empty()) s += '\n';
        s += b;
    }
    return s;
}

static void roller_refresh_btn(RollerCtl *c)
{
    if (!c || !c->lbl || c->arrows_btn) return;
    char b[32];
    roller_fmt(c, c->val, b, sizeof(b));
    set_text(c->lbl, b);
}

static void roller_close(RollerCtl *c)
{
    if (!c) return;
    if (c->pop) {
        lv_obj_t *p = c->pop;
        c->pop = nullptr;
        c->roller = nullptr;
        lv_obj_del(p);
    }
    if (c->btn) lv_obj_clear_state(c->btn, LV_STATE_CHECKED);
}

static int roller_sel_index(const RollerCtl *c, int value);
static void roller_rebuild(RollerCtl *c);

static void roller_event_cb(lv_event_t *e)
{
    RollerCtl *c = (RollerCtl *)lv_event_get_user_data(e);
    if (!c || c->updating) return;
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_VALUE_CHANGED && c->roller) {
        int idx = (int)lv_roller_get_selected(c->roller);
        int v = c->opt_min + idx * c->step;
        if (v < c->opt_min) v = c->opt_min;
        if (v > c->opt_max) v = c->opt_max;
        c->val = v;
        roller_refresh_btn(c);
        if (c->on_change) c->on_change(v);
    } else if (code == LV_EVENT_RELEASED) {
        if (c->on_release) c->on_release();
    }
}

static void roller_backdrop_cb(lv_event_t *e)
{
    RollerCtl *c = (RollerCtl *)lv_event_get_user_data(e);
    roller_close(c);
}

static void roller_popup_delete_cb(lv_event_t *e)
{
    RollerCtl *c = (RollerCtl *)lv_event_get_user_data(e);
    if (c) {
        c->pop = nullptr;
        c->roller = nullptr;
    }
}

static void roller_panel_cb(lv_event_t *e)
{
    lv_event_stop_bubbling(e);
}

static void roller_open(RollerCtl *c)
{
    if (!c || !c->btn || c->pop) return;
    lv_obj_t *scr = lv_scr_act();
    lv_area_t sa;
    lv_obj_get_coords(scr, &sa);
    int sw = lv_obj_get_width(scr), sh = lv_obj_get_height(scr);
    if (sw <= 0) sw = LCD_W;
    if (sh <= 0) sh = LCD_H;

    lv_obj_t *bd = lv_obj_create(scr);
    lv_obj_remove_style_all(bd);
    lv_obj_add_flag(bd, LV_OBJ_FLAG_FLOATING);
    lv_obj_clear_flag(bd, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(bd, sw, sh);
    lv_obj_add_flag(bd, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(bd, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(bd, LV_OPA_40, 0);
    lv_obj_add_event_cb(bd, roller_backdrop_cb, LV_EVENT_CLICKED, c);
    lv_obj_add_event_cb(bd, roller_popup_delete_cb, LV_EVENT_DELETE, c);
    // A floating child keeps its own position when the screen scrolls. Shift it so its
    // top-left corner sits on the visible screen corner, even after scrolling.
    lv_obj_update_layout(bd);
    lv_area_t ba;
    lv_obj_get_coords(bd, &ba);
    lv_obj_set_pos(bd, lv_obj_get_style_x(bd, LV_PART_MAIN) + sa.x1 - ba.x1,
                   lv_obj_get_style_y(bd, LV_PART_MAIN) + sa.y1 - ba.y1);
    lv_obj_update_layout(bd);
    lv_obj_move_foreground(bd);

    lv_obj_t *panel = lv_obj_create(bd);
    lv_obj_remove_style_all(panel);
    lv_obj_set_style_bg_color(panel, C_SURF, 0);
    lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(panel, C_ACCENT, 0);
    lv_obj_set_style_border_width(panel, 1, 0);
    lv_obj_set_style_radius(panel, 10, 0);
    lv_obj_set_style_shadow_width(panel, 16, 0);
    lv_obj_set_style_shadow_opa(panel, LV_OPA_40, 0);
    lv_obj_set_style_pad_all(panel, 4, 0);
    lv_obj_set_style_pad_row(panel, 4, 0);
    lv_obj_set_width(panel, 84);
    lv_obj_set_height(panel, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(panel, LV_FLEX_FLOW_COLUMN);
    lv_obj_clear_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(panel, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(panel, roller_panel_cb, LV_EVENT_CLICKED, nullptr);

    lv_obj_t *r = lv_roller_create(panel);
    lv_obj_set_width(r, LV_PCT(100));
    lv_obj_set_style_text_font(r, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(r, C_MUTED, 0);
    lv_obj_set_style_text_line_space(r, 6, 0);
    lv_obj_set_style_bg_opa(r, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(r, 0, 0);
    lv_obj_set_style_pad_all(r, 0, 0);
    lv_obj_set_style_bg_color(r, lv_color_hex(0x2B2350), LV_PART_SELECTED);
    lv_obj_set_style_bg_opa(r, LV_OPA_COVER, LV_PART_SELECTED);
    lv_obj_set_style_border_width(r, 0, LV_PART_SELECTED);
    lv_obj_set_style_radius(r, 6, LV_PART_SELECTED);
    lv_obj_set_style_text_color(r, C_TEXT, LV_PART_SELECTED);

    c->pop = bd;
    c->roller = r;
    roller_rebuild(c);
    lv_obj_add_event_cb(r, roller_event_cb, LV_EVENT_VALUE_CHANGED, c);
    lv_obj_add_event_cb(r, roller_event_cb, LV_EVENT_RELEASED, c);

    lv_obj_update_layout(panel);
    lv_coord_t pw = lv_obj_get_width(panel), ph = lv_obj_get_height(panel);
    lv_area_t a;
    lv_obj_get_coords(c->btn, &a);
    // Every roller opens to the left of its trigger, centred on the trigger height.
    int x = a.x1 - pw - 6;
    int y = a.y1 + ((a.y2 - a.y1 + 1) - ph) / 2;
    if (x < 4) x = 4;
    if (x + pw > sw - 4) x = sw - 4 - pw;
    if (y < 4) y = 4;
    if (y + ph > sh - 4) y = sh - 4 - ph;
    lv_obj_set_pos(panel, x - sa.x1, y - sa.y1);
    lv_obj_update_layout(scr);
    lv_obj_add_state(c->btn, LV_STATE_CHECKED);
}

static void roller_trigger_cb(lv_event_t *e)
{
    lv_obj_t *btn = lv_event_get_current_target(e);
    RollerCtl *c = (RollerCtl *)lv_obj_get_user_data(btn);
    if (!c || lv_obj_has_state(btn, LV_STATE_DISABLED)) return;
    if (c->suppress_click) {
        c->suppress_click = false;
        return;
    }
    if (c->pop) roller_close(c);
    else roller_open(c);
}

static void roller_press_cb(lv_event_t *e)
{
    RollerCtl *c = (RollerCtl *)lv_obj_get_user_data(lv_event_get_current_target(e));
    if (c) c->suppress_click = false;
}

static void roller_long_cb(lv_event_t *e)
{
    lv_obj_t *btn = lv_event_get_current_target(e);
    RollerCtl *c = (RollerCtl *)lv_obj_get_user_data(btn);
    if (!c || lv_obj_has_state(btn, LV_STATE_DISABLED)) return;
    c->suppress_click = true;
    if (c->on_long) c->on_long();
}

static void roller_delete_cb(lv_event_t *e)
{
    RollerCtl *c = (RollerCtl *)lv_event_get_user_data(e);
    if (!c) return;
    if (c->pop) {
        lv_obj_t *p = c->pop;
        c->pop = nullptr;
        c->roller = nullptr;
        lv_obj_del(p);
    }
    delete c;
}

static lv_obj_t *mk_roller_pill(lv_obj_t *parent, int value, int min, int max, int step, const char *prefix,
                                const char *suffix, bool show_sign, int scale, bool arrows_btn,
                                lv_coord_t w, lv_coord_t h)
{
    RollerCtl *c = new RollerCtl();
    c->min = min;
    c->max = max;
    c->step = step > 0 ? step : 1;
    c->opt_min = c->min;
    c->opt_max = c->max;
    c->prefix = prefix ? prefix : "";
    c->suffix = suffix ? suffix : "";
    c->show_sign = show_sign;
    c->scale = scale > 0 ? scale : 1;
    c->arrows_btn = arrows_btn;
    if (value < min) value = min;
    if (value > max) value = max;
    c->val = value;

    lv_obj_t *b = mk_btn(parent, nullptr, nullptr, nullptr, BTN_NORMAL, w, h);
    lv_obj_set_style_radius(b, 8, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(0x2B2350), LV_STATE_CHECKED);
    lv_obj_set_style_border_color(b, C_ACCENT, LV_STATE_CHECKED);
    lv_obj_add_style(b, &st_btn_off, LV_STATE_DISABLED);
    lv_obj_t *l = mk_label(b, "", &lv_font_montserrat_12, C_TEXT);
    lv_obj_add_style(l, &st_lbl_off, LV_STATE_DISABLED);
    lv_obj_center(l);
    c->btn = b;
    c->lbl = l;
    if (arrows_btn) {
        lv_label_set_text(l, LV_SYMBOL_UP "\n" LV_SYMBOL_DOWN);
        lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_line_space(l, 2, 0);
    } else {
        roller_refresh_btn(c);
    }
    lv_obj_set_user_data(b, c);
    lv_obj_add_event_cb(b, roller_trigger_cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(b, roller_press_cb, LV_EVENT_PRESSED, nullptr);
    lv_obj_add_event_cb(b, roller_long_cb, LV_EVENT_LONG_PRESSED, nullptr);
    lv_obj_add_event_cb(b, roller_delete_cb, LV_EVENT_DELETE, c);
    return b;
}

static RollerCtl *roller_ctl(lv_obj_t *btn) { return btn ? (RollerCtl *)lv_obj_get_user_data(btn) : nullptr; }

static int roller_get(lv_obj_t *btn)
{
    RollerCtl *c = roller_ctl(btn);
    return c ? c->val : 0;
}

static bool roller_is_open(lv_obj_t *btn)
{
    RollerCtl *c = roller_ctl(btn);
    return c && c->pop;
}

static void roller_close_btn(lv_obj_t *btn)
{
    RollerCtl *c = roller_ctl(btn);
    if (c) roller_close(c);
}

static int roller_sel_index(const RollerCtl *c, int value)
{
    int idx = (value - c->opt_min) / c->step;
    int cnt = (c->opt_max - c->opt_min) / c->step + 1;
    if (idx < 0) idx = 0;
    if (idx >= cnt) idx = cnt - 1;
    return idx;
}

static void roller_select(RollerCtl *c)
{
    if (!c || !c->roller) return;
    c->updating = true;
    lv_roller_set_selected(c->roller, (uint16_t)roller_sel_index(c, c->val), LV_ANIM_OFF);
    c->updating = false;
}

static void roller_rebuild(RollerCtl *c)
{
    if (!c || !c->roller) return;
    int total = (c->max - c->min) / c->step + 1;
    c->opt_min = c->min;
    c->opt_max = c->max;
    if (c->window > 0 && total > c->window) {
        int half = (c->window - 1) / 2;
        int center = (c->val - c->min) / c->step;
        if (center < 0) center = 0;
        if (center >= total) center = total - 1;
        int lo = center - half, hi = center + half;
        if (lo < 0) {
            hi -= lo;
            lo = 0;
        }
        if (hi >= total) {
            lo -= hi - (total - 1);
            hi = total - 1;
        }
        if (lo < 0) lo = 0;
        c->opt_min = c->min + lo * c->step;
        c->opt_max = c->min + hi * c->step;
    }
    c->updating = true;
    std::string opts = roller_options(c);
    lv_roller_set_options(c->roller, opts.c_str(), LV_ROLLER_MODE_NORMAL);
    lv_roller_set_visible_row_count(c->roller, 5);
    lv_roller_set_selected(c->roller, (uint16_t)roller_sel_index(c, c->val), LV_ANIM_OFF);
    c->updating = false;
}

static void roller_sync(lv_obj_t *btn, int value)
{
    RollerCtl *c = roller_ctl(btn);
    if (!c) return;
    if (value < c->min) value = c->min;
    if (value > c->max) value = c->max;
    c->val = value;
    roller_refresh_btn(c);
    if (!c->roller) return;
    if (value < c->opt_min || value > c->opt_max) roller_rebuild(c);
    else roller_select(c);
}

static void roller_set_range(lv_obj_t *btn, int lo, int hi)
{
    RollerCtl *c = roller_ctl(btn);
    if (!c || (c->min == lo && c->max == hi)) return;
    c->min = lo;
    c->max = hi;
    if (c->val < lo) c->val = lo;
    if (c->val > hi) c->val = hi;
    roller_refresh_btn(c);
    roller_rebuild(c);
}

static void roller_on_change(lv_obj_t *btn, std::function<void(int)> cb)
{
    RollerCtl *c = roller_ctl(btn);
    if (c) c->on_change = std::move(cb);
}

static void roller_on_release(lv_obj_t *btn, std::function<void()> cb)
{
    RollerCtl *c = roller_ctl(btn);
    if (c) c->on_release = std::move(cb);
}

// Row with a short name on the left and a roller pill on the right.
static lv_obj_t *mk_roller_row(lv_obj_t *p, const char *name)
{
    lv_obj_t *row = mk_box(p, LV_FLEX_FLOW_ROW);
    lv_obj_set_height(row, 30);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, 4, 0);
    lv_obj_t *l = mk_label(row, name, &lv_font_montserrat_12, C_MUTED);
    lv_obj_set_flex_grow(l, 1);
    lv_obj_set_width(l, 1);
    lv_obj_set_height(l, 16);
    lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
    return row;
}

// ---------------------------------------------------------------- state
enum ScreenId {
    SCR_HOME, SCR_SESSION, SCR_EDIT, SCR_TEXT, SCR_SETTINGS, SCR_WIFI, SCR_RADIO, SCR_RADIOSET, SCR_SPECTRUM,
    SCR_FT8, SCR_FT8DEF, SCR_STARTUP, SCR_PICK, SCR_ROTOR, SCR_AMP, SCR_POWER
};

static ScreenId s_cur = SCR_HOME;
static ScreenId s_settings_return = SCR_HOME;
static ScreenId s_mumble_return = SCR_SETTINGS; // Mumble server list: back goes to Settings
static ScreenId s_wifi_return = SCR_RADIO;
static ScreenId s_radioset_return = SCR_SETTINGS;

// widgets of the current screen (reset on every screen build)
struct W {
    lv_obj_t *wifi_chip_lbl, *wifi_chip_dot;
    lv_obj_t *ses_title, *ses_status, *ses_dot, *ses_channel, *ses_list, *ses_talker, *ses_mute, *ses_deaf;
    lv_obj_t *ses_ptt, *ses_ptt_lbl, *ses_ptt_sub, *ses_meter, *ses_tab_users, *ses_tab_ch;
    lv_obj_t *set_wifi_lbl, *set_ip_lbl, *set_mic_bar, *set_rx_bar, *set_aud_opus, *set_aud_mumble;
    lv_obj_t *rad_rx_meter, *rad_tx_meters, *rad_rx_cover, *rad_sm_read;
    lv_obj_t *wifi_list, *wifi_spinner, *wifi_status;
    lv_obj_t *edit_del_btn;
    // K4 radio page
    lv_obj_t *rad_status, *rad_dot, *rad_m, *rad_s, *rad_mode, *rad_rit, *rad_card, *rad_digit[10], *rad_rit_lbl, *rad_split_lbl;
    lv_obj_t *rad_dial, *rad_dial_dot, *rad_dial_step, *rad_ptt, *rad_ptt_lbl, *rad_cw, *rad_ssb, *rad_macro[6];
    lv_obj_t *rad_speed, *rad_speed_lbl, *rad_tx_lbl;
    lv_obj_t *rad_ssb_blk, *rad_cw_blk, *rad_ptt_sub;
    lv_obj_t *rad_band, *rad_band_lbl, *rad_mode_btn, *rad_mode_lbl, *rad_smeter, *rad_sm_cover;
    lv_obj_t *rad_swr_cover, *rad_pwr_cap, *rad_swr_cap;
    lv_obj_t *sp_tx, *sp_tx_lbl, *sp_macros;
    // startup page
    lv_obj_t *st_wifi_card, *st_wifi_l1, *st_wifi_l2, *st_wifi_btn, *st_wifi_dot, *st_k4_btn, *st_k4_lbl, *st_k4_ip;
    lv_obj_t *st_setup_card, *st_setup_lbl, *st_name, *st_url;
    lv_obj_t *st_batt_fill, *st_batt_bolt;
    // choose a radio (after Connect, when the station offers several)
    lv_obj_t *pick_list, *pick_note, *pick_power;
    // spectrum (landscape)
    lv_obj_t *sp_canvas, *sp_freq, *sp_mode, *sp_span, *sp_info, *sp_ms, *sp_grid_lbl[8], *sp_noscope;
    // FT8/FT4 (landscape)
    lv_obj_t *ft8_back, *ft8_mode8, *ft8_mode4, *ft8_def, *ft8_band, *ft8_dial, *ft8_slot, *ft8_log, *ft8_status;
    lv_obj_t *ft8_rx_hdr, *ft8_rx_row[5], *ft8_rx_lbl[5], *ft8_qso, *ft8_tx_lbl[5];
    lv_obj_t *ft8_en, *ft8_p1, *ft8_p2, *ft8_cq, *ft8_stop, *ft8_note;
    lv_obj_t *ft8d_grid, *ft8d_hz_lbl, *ft8d_retry_lbl, *ft8d_auto, *ft8d_auto_lbl, *ft8d_call, *ft8d_msg;
    lv_obj_t *rad_ft8_blk, *rad_ft8_btn;
    lv_obj_t *rad_ptt_icon, *rad_pan;
    // rotator map page
    lv_obj_t *rot_sel_btn[4], *rot_sel_lbl[4], *rot_map, *rot_info, *rot_deg, *rot_go, *rot_go_lbl, *rot_stop, *rot_preset[6];
    // amplifier page (landscape)
    lv_obj_t *amp_title, *amp_status, *amp_led, *amp_fwd, *amp_bar, *amp_ref, *amp_swr, *amp_info, *amp_fault;
    lv_obj_t *amp_btn[6], *amp_btn_lbl[6], *amp_extra[4], *amp_extra_lbl[4];
    // LPC9 outlet page
    lv_obj_t *pwr_status, *pwr_list;
};
static W w;

static UiSnapshot s_snap;
static uint32_t s_list_shown = 0xFFFFFFFF;
static bool s_tab_channels = false;
static bool s_ui_ptt = false;
// Power Control opened from the picker: after it closes, refresh the radios and open one if available.
static bool s_power_from_pick = false;
static bool s_power_check = false;
// Picker opened from inside a live screen (the radio page or Settings): while set, the
// picker stays open if the session is online, and Back returns there without a disconnect.
// SCR_STARTUP means Connect opened the picker: Back drops the link.
static ScreenId s_pick_return = SCR_STARTUP;
// FT8 page: the mode button picked FT8/FT4 (open the page when the station confirms),
// and the local Enable TX state (the rsp layer owns the lease).
static bool s_ft8_pending = false;
static bool s_ft8_tx_on = false;
static uint32_t s_ft8_tx_pending_until = 0;

static void build_home();
static void build_session();
static void build_settings();
static void audio_select(AudioSource src);
static void station_mumble_connect();
static void station_mumble_disconnect();
static void open_mumble_from_settings();
static void radio_update();
static void build_wifi();
static void build_radio();
static void build_radioset();
static void build_spectrum();
static void build_ft8();
static void build_ft8def();
static void set_checked(lv_obj_t *o, bool on);
static void set_disabled(lv_obj_t *o, bool off);
static void add_off_style(lv_obj_t *b, lv_obj_t *lbl);
static void build_startup();
static void startup_update();
static void build_pick();
static void pick_refresh();
static void open_pick_live(ScreenId from);
static void open_radio_cb(lv_event_t *);
static void build_edit();
static void build_rotor();
static void build_amp();
static void build_power();
static void rotator_update();
static void amp_update();
static void power_update();

// ---------------------------------------------------------------- documentation gallery
// /shot.bmp uses these snapshots instead of the live radio, Mumble and station data.
static bool s_gallery = false;
static k4::State s_g_k4;
static UiSnapshot s_g_mumble;
static rsp::Ft8State s_g_ft8;
static rsp::RadioList s_g_radios;
static rsp::RotatorList s_g_rot;
static rsp::AmpState s_g_amp;
static rsp::PowerState s_g_power;
static BatteryState s_g_batt;
static ServerCfg s_g_servers[2];
static const char *const kGalleryMacros[CW_MACROS] = {"CQ CQ W1VE", "TU", "5NN", "QRZ?", "AGN", "73"};

static void snap_k4(k4::State &out) { if (s_gallery) out = s_g_k4; else k4::snapshot(out); }
static void snap_mumble(UiSnapshot &out, bool with_lists)
{
    if (s_gallery) out = s_g_mumble;
    else mumble_app_snapshot(out, with_lists);
}
static void snap_ft8(rsp::Ft8State &out) { if (s_gallery) out = s_g_ft8; else rsp::ft8_snapshot(out); }
static void snap_radios(rsp::RadioList &out) { if (s_gallery) out = s_g_radios; else rsp::radios_snapshot(out); }
static void snap_rotators(rsp::RotatorList &out) { if (s_gallery) out = s_g_rot; else rsp::rotators_snapshot(out); }
static void snap_amp(rsp::AmpState &out) { if (s_gallery) out = s_g_amp; else rsp::amp_snapshot(out); }
static void snap_power(rsp::PowerState &out) { if (s_gallery) out = s_g_power; else rsp::power_snapshot(out); }

static int ui_server_count() { return s_gallery ? 2 : store_server_count(); }
static const ServerCfg &ui_server(int idx)
{
    if (s_gallery) {
        static const ServerCfg none = {};
        return (idx >= 0 && idx < 2) ? s_g_servers[idx] : none;
    }
    return store_server(idx);
}

static void show(ScreenId id)
{
    ScreenId prev = s_cur;
    memset(&w, 0, sizeof(w));
    s_list_shown = 0xFFFFFFFF;
    s_cur = id;
    // Leaving the FT8 pages gives the transmit lease back; decoding continues. Opening
    // Sequence Defaults keeps the FT8 QSO (and Enable TX) running behind it.
    bool was_ft8 = prev == SCR_FT8 || prev == SCR_FT8DEF;
    bool is_ft8 = id == SCR_FT8 || id == SCR_FT8DEF;
    if (was_ft8 && !is_ft8) {
        rsp::ft8_leave();
        s_ft8_tx_on = false;
    }
    if (id != SCR_RADIO) s_ft8_pending = false;
    // Leaving a page must not leave the transmitter keyed or a latched PTT on.
    if (s_ui_ptt) {
        s_ui_ptt = false;
        mumble_app_set_ptt(false);
        k4::set_ptt(false);
    }
    // The spectrum, FT8 and amplifier pages use the wide (landscape) panel.
    bool land = id == SCR_SPECTRUM || id == SCR_FT8 || id == SCR_FT8DEF || id == SCR_AMP;
    if (land != display_is_landscape()) {
        display_set_landscape(land);
        s_instant = true;
    }
    if (!s_gallery) {
        k4::spectrum_enable(id == SCR_SPECTRUM);
        if (id != SCR_RADIO) k4::smeter_enable(-1); // only polled while the K4 page shows it
    }
    switch (id) {
    case SCR_HOME: build_home(); break;
    case SCR_SESSION: build_session(); break;
    case SCR_SETTINGS: build_settings(); break;
    case SCR_WIFI: build_wifi(); break;
    case SCR_EDIT: build_edit(); break;
    case SCR_RADIO: build_radio(); break;
    case SCR_RADIOSET: build_radioset(); break;
    case SCR_SPECTRUM: build_spectrum(); break;
    case SCR_FT8: build_ft8(); break;
    case SCR_FT8DEF: build_ft8def(); break;
    case SCR_STARTUP: build_startup(); break;
    case SCR_PICK: build_pick(); break;
    case SCR_ROTOR: build_rotor(); break;
    case SCR_AMP: build_amp(); break;
    case SCR_POWER: build_power(); break;
    default: break;
    }
}

// ---------------------------------------------------------------- text entry
// 6-column keyboard maps sized for the 172 px wide portrait panel.
#define KF LV_KEYBOARD_CTRL_BTN_FLAGS
#define KP (LV_BTNMATRIX_CTRL_POPOVER | 1)
static const char *kb_lower[] = {"a", "b", "c", "d", "e", "f", "\n", "g", "h", "i", "j", "k", "l", "\n",
                                 "m", "n", "o", "p", "q", "r", "\n", "s", "t", "u", "v", "w", "x", "\n",
                                 "y", "z", ".", "-", "_", "@", "\n", "ABC", "1#", " ", LV_SYMBOL_BACKSPACE, "\n",
                                 LV_SYMBOL_CLOSE, LV_SYMBOL_OK, ""};
static const char *kb_upper[] = {"A", "B", "C", "D", "E", "F", "\n", "G", "H", "I", "J", "K", "L", "\n",
                                 "M", "N", "O", "P", "Q", "R", "\n", "S", "T", "U", "V", "W", "X", "\n",
                                 "Y", "Z", ".", "-", "_", "@", "\n", "abc", "1#", " ", LV_SYMBOL_BACKSPACE, "\n",
                                 LV_SYMBOL_CLOSE, LV_SYMBOL_OK, ""};
static const lv_btnmatrix_ctrl_t kb_txt_ctrl[] = {
    KP, KP, KP, KP, KP, KP, KP, KP, KP, KP, KP, KP, KP, KP, KP, KP, KP, KP, KP, KP, KP, KP, KP, KP, KP, KP, KP, KP, KP, KP,
    (lv_btnmatrix_ctrl_t)(KF | 2), (lv_btnmatrix_ctrl_t)(KF | 2), 2, (lv_btnmatrix_ctrl_t)(KF | 2),
    (lv_btnmatrix_ctrl_t)(KF | 1), (lv_btnmatrix_ctrl_t)(KF | 1)};
static const char *kb_spec[] = {"1", "2", "3", "4", "5", "6", "\n", "7", "8", "9", "0", ".", ":", "\n",
                                "@", "#", "$", "%", "&", "*", "\n", "-", "_", "+", "=", "/", "\\", "\n",
                                "!", "?", ",", ";", "'", "\"", "\n", "(", ")", "[", "]", "{", "}", "\n",
                                "<", ">", "|", "~", "^", "`", "\n", "abc", "ABC", " ", LV_SYMBOL_BACKSPACE, "\n",
                                LV_SYMBOL_CLOSE, LV_SYMBOL_OK, ""};
static const lv_btnmatrix_ctrl_t kb_spec_ctrl[] = {
    KP, KP, KP, KP, KP, KP, KP, KP, KP, KP, KP, KP, KP, KP, KP, KP, KP, KP, KP, KP, KP,
    KP, KP, KP, KP, KP, KP, KP, KP, KP, KP, KP, KP, KP, KP, KP, KP, KP, KP, KP, KP, KP,
    (lv_btnmatrix_ctrl_t)(KF | 2), (lv_btnmatrix_ctrl_t)(KF | 2), 2, (lv_btnmatrix_ctrl_t)(KF | 2),
    (lv_btnmatrix_ctrl_t)(KF | 1), (lv_btnmatrix_ctrl_t)(KF | 1)};

static std::function<void(const char *)> s_text_done;
static ScreenId s_text_return;
static lv_obj_t *s_text_ta = nullptr;

static void text_kb_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_READY) {
        std::string v = lv_textarea_get_text(s_text_ta);
        auto done = s_text_done;
        ScreenId ret = s_text_return;
        if (done) done(v.c_str());
        show(ret);
    } else if (code == LV_EVENT_CANCEL) {
        show(s_text_return);
    }
}

static void open_text(const char *title, const char *initial, bool password, bool numeric, int maxlen,
                      std::function<void(const char *)> done)
{
    s_text_done = std::move(done);
    s_text_return = s_cur;
    memset(&w, 0, sizeof(w));
    s_cur = SCR_TEXT;
    lv_obj_t *scr = mk_screen();
    lv_obj_set_style_pad_row(scr, 6, 0);
    mk_label(scr, title, &lv_font_montserrat_16, C_TEXT);

    lv_obj_t *ta = lv_textarea_create(scr);
    s_text_ta = ta;
    lv_textarea_set_one_line(ta, true);
    lv_textarea_set_max_length(ta, maxlen);
    lv_textarea_set_password_mode(ta, password);
    lv_textarea_set_text(ta, initial ? initial : "");
    if (numeric) lv_textarea_set_accepted_chars(ta, "0123456789");
    lv_obj_set_width(ta, LV_PCT(100));
    lv_obj_set_style_bg_color(ta, C_SURF, 0);
    lv_obj_set_style_border_color(ta, C_ACCENT, 0);
    lv_obj_set_style_border_width(ta, 1, 0);
    lv_obj_set_style_radius(ta, 10, 0);
    lv_obj_set_style_text_color(ta, C_TEXT, 0);
    lv_obj_set_style_text_font(ta, &lv_font_montserrat_16, 0);
    lv_obj_add_state(ta, LV_STATE_FOCUSED);

    if (password) {
        lv_obj_t *row = mk_box(scr, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_t *sw = lv_switch_create(row);
        lv_obj_set_size(sw, 40, 22);
        lv_obj_set_style_bg_color(sw, C_ACCENT, (lv_style_selector_t)LV_PART_INDICATOR | LV_STATE_CHECKED);
        lv_obj_add_event_cb(
            sw,
            [](lv_event_t *e) {
                lv_obj_t *s = lv_event_get_target(e);
                lv_textarea_set_password_mode(s_text_ta, !lv_obj_has_state(s, LV_STATE_CHECKED));
            },
            LV_EVENT_VALUE_CHANGED, nullptr);
        lv_obj_t *l = mk_label(row, "Show", &lv_font_montserrat_12, C_MUTED);
        lv_obj_set_style_pad_left(l, 8, 0);
    }

    lv_obj_t *kb = lv_keyboard_create(scr);
    lv_obj_set_width(kb, LV_PCT(100));
    lv_obj_set_flex_grow(kb, 1);
    lv_obj_set_style_bg_color(kb, C_BG, 0);
    lv_obj_set_style_border_width(kb, 0, 0);
    lv_obj_set_style_pad_all(kb, 0, 0);
    lv_obj_set_style_pad_gap(kb, 4, 0);
    lv_obj_set_style_bg_color(kb, C_SURF2, LV_PART_ITEMS);
    lv_obj_set_style_text_color(kb, C_TEXT, LV_PART_ITEMS);
    lv_obj_set_style_text_font(kb, &lv_font_montserrat_16, LV_PART_ITEMS);
    lv_obj_set_style_radius(kb, 8, LV_PART_ITEMS);
    lv_obj_set_style_border_width(kb, 0, LV_PART_ITEMS);
    lv_obj_set_style_shadow_width(kb, 0, LV_PART_ITEMS);
    lv_obj_set_style_bg_color(kb, lv_color_hex(0x2B2350), (lv_style_selector_t)LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(kb, C_ACCENT, (lv_style_selector_t)LV_PART_ITEMS | LV_STATE_PRESSED);
    if (numeric) {
        lv_keyboard_set_mode(kb, LV_KEYBOARD_MODE_NUMBER);
    } else {
        lv_keyboard_set_map(kb, LV_KEYBOARD_MODE_TEXT_LOWER, kb_lower, kb_txt_ctrl);
        lv_keyboard_set_map(kb, LV_KEYBOARD_MODE_TEXT_UPPER, kb_upper, kb_txt_ctrl);
        lv_keyboard_set_map(kb, LV_KEYBOARD_MODE_SPECIAL, kb_spec, kb_spec_ctrl);
        lv_keyboard_set_mode(kb, LV_KEYBOARD_MODE_TEXT_LOWER);
        lv_keyboard_set_popovers(kb, true);
    }
    lv_keyboard_set_textarea(kb, ta);
    lv_obj_add_event_cb(kb, text_kb_cb, LV_EVENT_READY, nullptr);
    lv_obj_add_event_cb(kb, text_kb_cb, LV_EVENT_CANCEL, nullptr);
    go(scr);
}

// ---------------------------------------------------------------- HOME
static ServerCfg station_mumble_cfg()
{
    const StationCfg &sc = store_station();
    ServerCfg m = sc.mumble;
    if (!m.name[0]) strlcpy(m.name, sc.name[0] ? sc.name : "Station", sizeof(m.name));
    if (!m.port) m.port = 64738;
    return m;
}

// The station's own Mumble server is always the first entry on the server page.
static bool home_station_srv() { return !s_gallery && store_station().mumble.host[0] != 0; }

static void home_station_connect_cb(lv_event_t *)
{
    audio_select(AUDIO_SRC_MUMBLE);
    station_mumble_connect();
    s_tab_channels = false;
    show(SCR_SESSION);
}

static void home_connect_cb(lv_event_t *e)
{
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (idx < 0 || idx >= store_server_count()) return;
    store_settings_mut().last_server = (int8_t)idx;
    store_save_settings();
    mumble_app_connect(store_server(idx));
    s_tab_channels = false;
    show(SCR_SESSION);
}

static ServerCfg s_edit;
static int s_edit_idx = -1; // >=0 saved server, -1 new server, -2 station server
static bool s_del_armed = false;

static void home_edit_cb(lv_event_t *e)
{
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    s_edit_idx = idx;
    if (idx == -2) {
        s_edit = station_mumble_cfg();
    } else if (idx >= 0) {
        s_edit = store_server(idx);
    } else {
        memset(&s_edit, 0, sizeof(s_edit));
        s_edit.port = 64738;
    }
    s_del_armed = false;
    show(SCR_EDIT);
}

static void open_settings_cb(lv_event_t *)
{
    s_settings_return = s_cur;
    show(SCR_SETTINGS);
}

static void build_home()
{
    lv_obj_t *scr = mk_screen();

    // Header: back to Settings | "Mumble servers" | settings
    mk_header(scr, "Mumble", [](lv_event_t *) { show(s_mumble_return); }, LV_SYMBOL_SETTINGS, open_settings_cb);

    // Wi-Fi status chip (tap -> Wi-Fi setup)
    lv_obj_t *chip = lv_obj_create(scr);
    lv_obj_remove_style_all(chip);
    lv_obj_add_style(chip, &st_chip, 0);
    lv_obj_set_size(chip, LV_PCT(100), 28);
    lv_obj_set_flex_flow(chip, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(chip, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(chip, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(chip, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(
        chip,
        [](lv_event_t *) {
            s_wifi_return = SCR_HOME;
            show(SCR_WIFI);
        },
        LV_EVENT_CLICKED, nullptr);
    w.wifi_chip_dot = lv_obj_create(chip);
    lv_obj_remove_style_all(w.wifi_chip_dot);
    lv_obj_set_size(w.wifi_chip_dot, 8, 8);
    lv_obj_set_style_radius(w.wifi_chip_dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(w.wifi_chip_dot, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(w.wifi_chip_dot, C_MUTED, 0);
    w.wifi_chip_lbl = mk_label(chip, "Wi-Fi", &lv_font_montserrat_12, C_MUTED);
    lv_obj_set_style_pad_left(w.wifi_chip_lbl, 6, 0);
    lv_obj_set_flex_grow(w.wifi_chip_lbl, 1);
    lv_label_set_long_mode(w.wifi_chip_lbl, LV_LABEL_LONG_DOT);

    // Servers section
    lv_obj_t *sh = mk_box(scr, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(sh, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    mk_section(sh, "SERVERS");
    mk_btn(sh, LV_SYMBOL_PLUS, home_edit_cb, (void *)(intptr_t)-1, BTN_ACCENT, 36, 30);

    lv_obj_t *list = lv_obj_create(scr);
    lv_obj_remove_style_all(list);
    lv_obj_set_width(list, LV_PCT(100));
    lv_obj_set_flex_grow(list, 1);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(list, 8, 0);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_OFF);

    int stn_off = home_station_srv() ? 1 : 0;
    int n = ui_server_count() + stn_off;
    if (n == 0) {
        lv_obj_t *c = mk_card(list);
        lv_obj_set_style_pad_all(c, 14, 0);
        lv_obj_set_flex_align(c, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        mk_label(c, LV_SYMBOL_LIST, &lv_font_montserrat_24, C_MUTED);
        mk_label(c, "No servers yet", &lv_font_montserrat_14, C_TEXT);
        lv_obj_t *t = mk_label(c, "Add a Mumble server to get started.", &lv_font_montserrat_12, C_MUTED);
        lv_label_set_long_mode(t, LV_LABEL_LONG_WRAP);
        lv_obj_set_width(t, LV_PCT(100));
        lv_obj_set_style_text_align(t, LV_TEXT_ALIGN_CENTER, 0);
        mk_btn(c, LV_SYMBOL_PLUS "  Add server", home_edit_cb, (void *)(intptr_t)-1, BTN_ACCENT);
    }
    for (int i = 0; i < n; i++) {
        bool is_stn = stn_off && i == 0;
        int idx = i - stn_off;
        ServerCfg sv = is_stn ? station_mumble_cfg() : ui_server(idx);
        int edit_id = is_stn ? -2 : idx;
        lv_obj_t *c = lv_obj_create(list);
        lv_obj_remove_style_all(c);
        lv_obj_add_style(c, &st_card, 0);
        lv_obj_add_style(c, &st_btn_pr, LV_STATE_PRESSED);
        if (!is_stn && idx == store_settings().last_server)
            lv_obj_set_style_border_color(c, lv_color_hex(0x3D3470), 0);
        lv_obj_set_size(c, LV_PCT(100), 64);
        lv_obj_set_style_pad_all(c, 0, 0);
        lv_obj_set_style_pad_left(c, 12, 0);
        lv_obj_clear_flag(c, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
        if (is_stn) lv_obj_add_event_cb(c, home_station_connect_cb, LV_EVENT_SHORT_CLICKED, nullptr);
        else lv_obj_add_event_cb(c, home_connect_cb, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)idx);
        lv_obj_add_event_cb(c, home_edit_cb, LV_EVENT_LONG_PRESSED, (void *)(intptr_t)edit_id);

        lv_obj_t *nm = mk_label(c, sv.name[0] ? sv.name : sv.host, &lv_font_montserrat_16, C_TEXT);
        lv_obj_set_size(nm, CW - 12 - 40, 22);
        lv_label_set_long_mode(nm, LV_LABEL_LONG_DOT);
        lv_obj_align(nm, LV_ALIGN_TOP_LEFT, 0, 12);
        char hp[96];
        snprintf(hp, sizeof(hp), "%s:%u", sv.host, sv.port);
        lv_obj_t *hl = mk_label(c, hp, &lv_font_montserrat_12, C_MUTED);
        lv_obj_set_size(hl, CW - 12 - 40, 16);
        lv_label_set_long_mode(hl, LV_LABEL_LONG_DOT);
        lv_obj_align(hl, LV_ALIGN_TOP_LEFT, 0, 36);
        lv_obj_t *eb = mk_btn(c, LV_SYMBOL_EDIT, home_edit_cb, (void *)(intptr_t)edit_id, BTN_NORMAL, 34, 34);
        lv_obj_set_style_bg_opa(eb, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(eb, 0, 0);
        lv_obj_set_style_text_color(eb, C_MUTED, 0);
        lv_obj_align(eb, LV_ALIGN_RIGHT_MID, -4, 0);
    }

    lv_obj_t *hint = mk_label(scr, "Tap to connect  -  hold to edit", &lv_font_montserrat_12, lv_color_hex(0x5B6375));
    lv_obj_set_width(hint, LV_PCT(100));
    lv_obj_set_style_text_align(hint, LV_TEXT_ALIGN_CENTER, 0);
    go(scr);
}

// ---------------------------------------------------------------- EDIT SERVER
enum Field { F_NAME, F_HOST, F_PORT, F_USER, F_PASS, F_CHAN };

static void edit_field_cb(lv_event_t *e)
{
    Field f = (Field)(intptr_t)lv_event_get_user_data(e);
    char port[8];
    snprintf(port, sizeof(port), "%u", s_edit.port);
    switch (f) {
    case F_NAME:
        open_text("Display name", s_edit.name, false, false, sizeof(s_edit.name) - 1,
                  [](const char *v) { strlcpy(s_edit.name, v, sizeof(s_edit.name)); });
        break;
    case F_HOST:
        open_text("Host / IP", s_edit.host, false, false, sizeof(s_edit.host) - 1,
                  [](const char *v) { strlcpy(s_edit.host, v, sizeof(s_edit.host)); });
        break;
    case F_PORT:
        open_text("Port", port, false, true, 5, [](const char *v) {
            int p = atoi(v);
            s_edit.port = (p > 0 && p < 65536) ? (uint16_t)p : 64738;
        });
        break;
    case F_USER:
        open_text("Username", s_edit.user, false, false, sizeof(s_edit.user) - 1,
                  [](const char *v) { strlcpy(s_edit.user, v, sizeof(s_edit.user)); });
        break;
    case F_PASS:
        open_text("Server password", s_edit.pass, true, false, sizeof(s_edit.pass) - 1,
                  [](const char *v) { strlcpy(s_edit.pass, v, sizeof(s_edit.pass)); });
        break;
    case F_CHAN:
        open_text("Join channel", s_edit.channel, false, false, sizeof(s_edit.channel) - 1,
                  [](const char *v) { strlcpy(s_edit.channel, v, sizeof(s_edit.channel)); });
        break;
    }
}

static void mk_field(lv_obj_t *p, const char *label, const char *value, const char *placeholder, Field f)
{
    lv_obj_t *c = lv_obj_create(p);
    lv_obj_remove_style_all(c);
    lv_obj_add_style(c, &st_card, 0);
    lv_obj_add_style(c, &st_btn_pr, LV_STATE_PRESSED);
    lv_obj_set_size(c, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_all(c, 8, 0);
    lv_obj_set_style_pad_left(c, 10, 0);
    lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(c, 2, 0);
    lv_obj_clear_flag(c, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(c, edit_field_cb, LV_EVENT_CLICKED, (void *)(intptr_t)f);
    mk_label(c, label, &lv_font_montserrat_12, C_MUTED);
    bool empty = !value || !value[0];
    lv_obj_t *v = mk_label(c, empty ? placeholder : value, &lv_font_montserrat_14, empty ? lv_color_hex(0x5B6375) : C_TEXT);
    lv_obj_set_width(v, LV_PCT(100));
    lv_label_set_long_mode(v, LV_LABEL_LONG_DOT);
}

static void edit_save_cb(lv_event_t *)
{
    if (!s_edit.host[0]) {
        open_text("Host / IP (required)", "", false, false, sizeof(s_edit.host) - 1,
                  [](const char *v) { strlcpy(s_edit.host, v, sizeof(s_edit.host)); });
        return;
    }
    if (!s_edit.name[0]) strlcpy(s_edit.name, s_edit.host, sizeof(s_edit.name));
    if (s_edit.port == 0) s_edit.port = 64738;
    if (s_edit_idx == -2) {
        store_station_mut().mumble = s_edit;
        store_save_station();
    } else {
        store_server_put(s_edit_idx, s_edit);
    }
    show(SCR_HOME);
}

static void edit_delete_cb(lv_event_t *)
{
    if (!s_del_armed) {
        s_del_armed = true;
        lv_label_set_text(lv_obj_get_child(w.edit_del_btn, 0), "Tap again to delete");
        return;
    }
    store_server_delete(s_edit_idx);
    show(SCR_HOME);
}

static void build_edit()
{
    lv_obj_t *scr = mk_screen();
    lv_obj_set_style_pad_row(scr, 6, 0);
    lv_obj_add_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    mk_header(scr, s_edit_idx == -2 ? "Station" : (s_edit_idx < 0 ? "New server" : "Edit server"),
              [](lv_event_t *) { show(SCR_HOME); });
    char port[8];
    snprintf(port, sizeof(port), "%u", s_edit.port);
    mk_field(scr, "NAME", s_edit.name, "My server", F_NAME);
    mk_field(scr, "HOST", s_edit.host, "mumble.example.com", F_HOST);
    mk_field(scr, "PORT", port, "64738", F_PORT);
    mk_field(scr, "USERNAME", s_edit.user, "(auto: RemoteStick-XXXX)", F_USER);
    mk_field(scr, "PASSWORD", s_edit.pass[0] ? "********" : "", "(none)", F_PASS);
    mk_field(scr, "CHANNEL", s_edit.channel, "(root)", F_CHAN);
    mk_btn(scr, LV_SYMBOL_SAVE "  Save", edit_save_cb, nullptr, BTN_ACCENT, LV_PCT(100), 44);
    if (s_edit_idx >= 0) {
        w.edit_del_btn = mk_btn(scr, LV_SYMBOL_TRASH "  Delete", edit_delete_cb, nullptr, BTN_DANGER, LV_PCT(100), 40);
    }
    go(scr);
}

// ---------------------------------------------------------------- SESSION
static void ses_leave_cb(lv_event_t *)
{
    s_ui_ptt = false;
    mumble_app_set_ptt(false);
    mumble_app_disconnect();
    show(SCR_HOME);
}

static void ses_tab_cb(lv_event_t *e)
{
    s_tab_channels = (bool)(intptr_t)lv_event_get_user_data(e);
    s_list_shown = 0xFFFFFFFF; // force rebuild
}

static void ses_join_cb(lv_event_t *e)
{
    mumble_app_join((uint32_t)(uintptr_t)lv_event_get_user_data(e));
    s_tab_channels = false;
    s_list_shown = 0xFFFFFFFF;
}

static void ses_ptt_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (store_settings().latch_ptt) {
        if (code == LV_EVENT_CLICKED) s_ui_ptt = !s_ui_ptt;
    } else {
        if (code == LV_EVENT_PRESSED) s_ui_ptt = true;
        if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) s_ui_ptt = false;
    }
}

static lv_obj_t *mk_toggle(lv_obj_t *p, const char *txt, lv_event_cb_t cb)
{
    lv_obj_t *b = mk_btn(p, txt, cb, nullptr, BTN_NORMAL, (CW - 8) / 2, 40);
    lv_obj_set_style_bg_color(b, lv_color_hex(0x3A1518), LV_STATE_CHECKED);
    lv_obj_set_style_border_color(b, C_DANGER, LV_STATE_CHECKED);
    lv_obj_set_style_text_color(b, lv_color_hex(0xFCA5A5), LV_STATE_CHECKED);
    return b;
}

static void build_session()
{
    lv_obj_t *scr = mk_screen();
    lv_obj_set_style_pad_row(scr, 8, 0);

    // top bar: title row, then link status on its own line
    lv_obj_t *top = mk_box(scr, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_height(top, 54);
    lv_obj_set_style_pad_row(top, 2, 0);
    lv_obj_t *trow = mk_box(top, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(trow, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    mk_btn(trow, LV_SYMBOL_LEFT, ses_leave_cb, nullptr, BTN_NORMAL, 26, 36);
    w.ses_title = mk_label(trow, "", &lv_font_montserrat_14, C_TEXT);
    lv_obj_set_flex_grow(w.ses_title, 1);
    lv_obj_set_width(w.ses_title, 1);
    lv_obj_set_height(w.ses_title, 18);
    lv_obj_set_style_pad_left(w.ses_title, 5, 0);
    lv_label_set_long_mode(w.ses_title, LV_LABEL_LONG_DOT);
    lv_obj_t *k4b = mk_btn(trow, "Rig", open_radio_cb, nullptr, BTN_NORMAL, 26, 36);
    lv_obj_set_style_text_font(k4b, &lv_font_montserrat_12, 0);
    mk_btn(trow, LV_SYMBOL_SETTINGS, open_settings_cb, nullptr, BTN_NORMAL, 26, 36);
    lv_obj_t *strow = mk_box(top, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(strow, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_left(strow, 31, 0);
    w.ses_dot = lv_obj_create(strow);
    lv_obj_remove_style_all(w.ses_dot);
    lv_obj_set_size(w.ses_dot, 7, 7);
    lv_obj_set_style_radius(w.ses_dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(w.ses_dot, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(w.ses_dot, C_WARN, 0);
    w.ses_status = mk_label(strow, "Connecting", &lv_font_montserrat_12, C_MUTED);
    lv_obj_set_style_pad_left(w.ses_status, 5, 0);
    lv_obj_set_flex_grow(w.ses_status, 1);
    lv_obj_set_width(w.ses_status, 1);
    lv_obj_set_height(w.ses_status, 16);
    lv_label_set_long_mode(w.ses_status, LV_LABEL_LONG_DOT);

    // channel card
    lv_obj_t *cc = mk_card(scr);
    lv_obj_set_style_pad_all(cc, 10, 0);
    lv_obj_set_style_bg_grad_color(cc, lv_color_hex(0x1A1733), 0);
    lv_obj_set_style_bg_grad_dir(cc, LV_GRAD_DIR_VER, 0);
    mk_section(cc, "CHANNEL");
    w.ses_channel = mk_label(cc, "-", &lv_font_montserrat_20, C_TEXT);
    lv_obj_set_width(w.ses_channel, LV_PCT(100));
    lv_label_set_long_mode(w.ses_channel, LV_LABEL_LONG_DOT);

    // tabs
    lv_obj_t *tabs = mk_box(scr, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(tabs, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    w.ses_tab_users = mk_btn(tabs, "Users", ses_tab_cb, (void *)(intptr_t)0, BTN_NORMAL, (CW - 6) / 2, 30);
    w.ses_tab_ch = mk_btn(tabs, "Channels", ses_tab_cb, (void *)(intptr_t)1, BTN_NORMAL, (CW - 6) / 2, 30);
    lv_obj_set_style_text_font(w.ses_tab_users, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_font(w.ses_tab_ch, &lv_font_montserrat_12, 0);

    // list
    w.ses_list = lv_obj_create(scr);
    lv_obj_remove_style_all(w.ses_list);
    lv_obj_add_style(w.ses_list, &st_card, 0);
    lv_obj_set_style_pad_all(w.ses_list, 6, 0);
    lv_obj_set_width(w.ses_list, LV_PCT(100));
    lv_obj_set_flex_grow(w.ses_list, 1);
    lv_obj_set_flex_flow(w.ses_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(w.ses_list, 2, 0);
    lv_obj_set_scroll_dir(w.ses_list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(w.ses_list, LV_SCROLLBAR_MODE_OFF);

    // talker strip
    w.ses_talker = mk_label(scr, "", &lv_font_montserrat_12, C_OK);
    lv_obj_set_width(w.ses_talker, LV_PCT(100));
    lv_label_set_long_mode(w.ses_talker, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(w.ses_talker, LV_TEXT_ALIGN_CENTER, 0);

    // mute / deafen
    lv_obj_t *tg = mk_box(scr, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(tg, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    w.ses_mute = mk_toggle(tg, LV_SYMBOL_MUTE " Mute", [](lv_event_t *) { mumble_app_set_mute(!s_snap.self_mute); });
    w.ses_deaf = mk_toggle(tg, LV_SYMBOL_VOLUME_MAX " Deaf", [](lv_event_t *) { mumble_app_set_deaf(!s_snap.self_deaf); });

    // push-to-talk
    w.ses_ptt = lv_btn_create(scr);
    lv_obj_remove_style_all(w.ses_ptt);
    lv_obj_set_size(w.ses_ptt, LV_PCT(100), 132);
    lv_obj_set_style_radius(w.ses_ptt, 20, 0);
    lv_obj_set_style_bg_opa(w.ses_ptt, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(w.ses_ptt, lv_color_hex(0x1E1A3A), 0);
    lv_obj_set_style_bg_grad_color(w.ses_ptt, lv_color_hex(0x15132A), 0);
    lv_obj_set_style_bg_grad_dir(w.ses_ptt, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_border_width(w.ses_ptt, 2, 0);
    lv_obj_set_style_border_color(w.ses_ptt, C_ACCENT, 0);
    lv_obj_set_style_shadow_color(w.ses_ptt, C_ACCENT, 0);
    lv_obj_set_style_shadow_width(w.ses_ptt, 18, 0);
    lv_obj_set_style_shadow_opa(w.ses_ptt, LV_OPA_40, 0);
    lv_obj_add_event_cb(w.ses_ptt, ses_ptt_cb, LV_EVENT_ALL, nullptr);
    lv_obj_clear_flag(w.ses_ptt, LV_OBJ_FLAG_SCROLL_ON_FOCUS);
    lv_obj_t *mic = mk_label(w.ses_ptt, LV_SYMBOL_AUDIO, &lv_font_montserrat_28, C_TEXT);
    lv_obj_align(mic, LV_ALIGN_TOP_MID, 0, 18);
    w.ses_ptt_lbl = mk_label(w.ses_ptt, "PUSH TO TALK", &lv_font_montserrat_14, C_TEXT);
    lv_obj_set_style_text_letter_space(w.ses_ptt_lbl, 1, 0);
    lv_obj_align(w.ses_ptt_lbl, LV_ALIGN_TOP_MID, 0, 60);
    w.ses_ptt_sub = mk_label(w.ses_ptt, store_settings().latch_ptt ? "tap to toggle" : "hold  -  or BOOT key",
                             &lv_font_montserrat_12, C_MUTED);
    lv_obj_align(w.ses_ptt_sub, LV_ALIGN_TOP_MID, 0, 82);
    w.ses_meter = lv_bar_create(w.ses_ptt);
    lv_obj_set_size(w.ses_meter, CW - 40, 6);
    lv_obj_align(w.ses_meter, LV_ALIGN_BOTTOM_MID, 0, -14);
    lv_bar_set_range(w.ses_meter, 0, 100);
    lv_obj_set_style_bg_color(w.ses_meter, lv_color_hex(0x2A2650), 0);
    lv_obj_set_style_bg_color(w.ses_meter, C_OK, LV_PART_INDICATOR);
    lv_obj_set_style_radius(w.ses_meter, 3, 0);
    lv_obj_set_style_radius(w.ses_meter, 3, LV_PART_INDICATOR);
    go(scr);
}

static void session_rebuild_list()
{
    lv_obj_t *L = w.ses_list;
    lv_obj_clean(L);
    lv_obj_set_style_bg_color(w.ses_tab_users, s_tab_channels ? C_SURF2 : lv_color_hex(0x2B2350), 0);
    lv_obj_set_style_border_color(w.ses_tab_users, s_tab_channels ? C_BORDER : C_ACCENT, 0);
    lv_obj_set_style_bg_color(w.ses_tab_ch, s_tab_channels ? lv_color_hex(0x2B2350) : C_SURF2, 0);
    lv_obj_set_style_border_color(w.ses_tab_ch, s_tab_channels ? C_ACCENT : C_BORDER, 0);

    if (s_snap.conn != AppConn::CONNECTED) {
        lv_obj_set_flex_align(L, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        mk_spacer(L, 40);
        lv_obj_t *sp = lv_spinner_create(L, 1000, 60);
        lv_obj_set_size(sp, 40, 40);
        lv_obj_set_style_arc_color(sp, C_ACCENT, LV_PART_INDICATOR);
        lv_obj_set_style_arc_color(sp, C_SURF2, 0);
        lv_obj_set_style_arc_width(sp, 4, 0);
        lv_obj_set_style_arc_width(sp, 4, LV_PART_INDICATOR);
        lv_obj_t *t = mk_label(L, s_snap.error.empty() ? "Connecting to server..." : s_snap.error.c_str(),
                               &lv_font_montserrat_12, s_snap.error.empty() ? C_MUTED : C_WARN);
        lv_obj_set_width(t, LV_PCT(100));
        lv_label_set_long_mode(t, LV_LABEL_LONG_WRAP);
        lv_obj_set_style_text_align(t, LV_TEXT_ALIGN_CENTER, 0);
        return;
    }
    lv_obj_set_flex_align(L, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

    if (!s_tab_channels) {
        if (s_snap.users.empty()) mk_label(L, "Nobody here", &lv_font_montserrat_12, C_MUTED);
        for (const auto &u : s_snap.users) {
            lv_obj_t *row = mk_box(L, LV_FLEX_FLOW_ROW);
            lv_obj_set_height(row, 30);
            lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
            lv_obj_set_style_pad_hor(row, 4, 0);
            lv_obj_set_style_radius(row, 8, 0);
            if (u.talking) {
                lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
                lv_obj_set_style_bg_color(row, lv_color_hex(0x12301F), 0);
            }
            lv_obj_t *dot = lv_obj_create(row);
            lv_obj_remove_style_all(dot);
            lv_obj_set_size(dot, 10, 10);
            lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
            lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
            lv_obj_set_style_bg_color(dot, u.talking ? C_OK : lv_color_hex(0x3A4150), 0);
            if (u.talking) {
                lv_obj_set_style_shadow_color(dot, C_OK, 0);
                lv_obj_set_style_shadow_width(dot, 10, 0);
            }
            lv_obj_t *nm = mk_label(row, u.name.c_str(), &lv_font_montserrat_14, u.me ? C_ACCENT2 : C_TEXT);
            lv_obj_set_flex_grow(nm, 1);
            lv_obj_set_style_pad_left(nm, 8, 0);
            lv_label_set_long_mode(nm, LV_LABEL_LONG_DOT);
            if (u.deaf) mk_label(row, LV_SYMBOL_VOLUME_MAX, &lv_font_montserrat_12, C_DANGER);
            else if (u.muted) mk_label(row, LV_SYMBOL_MUTE, &lv_font_montserrat_12, C_DANGER);
        }
    } else {
        for (const auto &c : s_snap.channels) {
            bool here = c.id == s_snap.channel_id;
            lv_obj_t *row = lv_obj_create(L);
            lv_obj_remove_style_all(row);
            lv_obj_set_size(row, LV_PCT(100), 32);
            lv_obj_set_style_radius(row, 8, 0);
            lv_obj_set_style_bg_opa(row, here ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
            lv_obj_set_style_bg_color(row, lv_color_hex(0x2B2350), 0);
            lv_obj_set_style_bg_opa(row, LV_OPA_COVER, LV_STATE_PRESSED);
            lv_obj_set_style_bg_color(row, lv_color_hex(0x2A3140), LV_STATE_PRESSED);
            lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
            lv_obj_set_style_pad_left(row, 4 + (c.depth > 4 ? 4 : c.depth) * 8, 0);
            lv_obj_set_style_pad_right(row, 4, 0);
            lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_event_cb(row, ses_join_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)c.id);
            lv_obj_t *nm = mk_label(row, c.name.c_str(), &lv_font_montserrat_14, here ? C_TEXT : lv_color_hex(0xC4C9D4));
            lv_obj_set_flex_grow(nm, 1);
            lv_label_set_long_mode(nm, LV_LABEL_LONG_DOT);
            if (c.users > 0) {
                char b[12];
                snprintf(b, sizeof(b), "%d", c.users);
                lv_obj_t *bd = mk_label(row, b, &lv_font_montserrat_12, C_TEXT);
                lv_obj_set_style_bg_opa(bd, LV_OPA_COVER, 0);
                lv_obj_set_style_bg_color(bd, C_ACCENT, 0);
                lv_obj_set_style_radius(bd, LV_RADIUS_CIRCLE, 0);
                lv_obj_set_style_pad_hor(bd, 6, 0);
                lv_obj_set_style_pad_ver(bd, 1, 0);
            }
        }
    }
}

static void session_update()
{
    const UiSnapshot &s = s_snap;
    set_text(w.ses_title, s.server_name.c_str());
    char st[64];
    lv_color_t dc = C_WARN;
    switch (s.conn) {
    case AppConn::CONNECTED:
        snprintf(st, sizeof(st), "%.0f ms %s", s.ping_ms, s.udp ? "UDP" : "TCP");
        dc = C_OK;
        break;
    case AppConn::AUTHENTICATING: snprintf(st, sizeof(st), "Authenticating"); break;
    case AppConn::WAIT_WIFI: snprintf(st, sizeof(st), "Waiting for Wi-Fi"); break;
    case AppConn::FAILED:
        snprintf(st, sizeof(st), "Rejected");
        dc = C_DANGER;
        break;
    default: snprintf(st, sizeof(st), "Connecting"); break;
    }
    set_text(w.ses_status, st);
    lv_obj_set_style_bg_color(w.ses_dot, dc, 0);
    set_text(w.ses_channel, s.conn == AppConn::CONNECTED ? s.channel_name.c_str() : "-");

    std::string talk;
    if (s.tx) talk = LV_SYMBOL_AUDIO "  Transmitting";
    else if (s.rx_active && !s.talker.empty()) talk = LV_SYMBOL_VOLUME_MAX "  " + s.talker;
    set_text(w.ses_talker, talk.c_str());
    lv_obj_set_style_text_color(w.ses_talker, s.tx ? C_DANGER : C_OK, 0);

    if (s.self_mute) lv_obj_add_state(w.ses_mute, LV_STATE_CHECKED);
    else lv_obj_clear_state(w.ses_mute, LV_STATE_CHECKED);
    if (s.self_deaf) lv_obj_add_state(w.ses_deaf, LV_STATE_CHECKED);
    else lv_obj_clear_state(w.ses_deaf, LV_STATE_CHECKED);

    bool can_tx = s.conn == AppConn::CONNECTED && !s.self_mute;
    lv_color_t pc = s.tx ? C_DANGER : (can_tx ? C_ACCENT : lv_color_hex(0x3A4150));
    lv_obj_set_style_border_color(w.ses_ptt, pc, 0);
    lv_obj_set_style_shadow_color(w.ses_ptt, pc, 0);
    lv_obj_set_style_shadow_opa(w.ses_ptt, s.tx ? LV_OPA_70 : (can_tx ? LV_OPA_30 : LV_OPA_0), 0);
    lv_obj_set_style_bg_color(w.ses_ptt, s.tx ? lv_color_hex(0x3A1518) : lv_color_hex(0x1E1A3A), 0);
    lv_obj_set_style_bg_grad_color(w.ses_ptt, s.tx ? lv_color_hex(0x220C0E) : lv_color_hex(0x15132A), 0);
    set_text(w.ses_ptt_lbl, s.tx ? "TRANSMITTING" : (s.self_mute ? "MUTED" : "PUSH TO TALK"));
    lv_bar_set_value(w.ses_meter, s.tx ? audio_mic_level() : audio_out_level(), LV_ANIM_OFF);
    lv_obj_set_style_bg_color(w.ses_meter, s.tx ? C_DANGER : C_OK, LV_PART_INDICATOR);

    if (s.list_version != s_list_shown) {
        s_list_shown = s.list_version;
        session_rebuild_list();
    }
}

// ---------------------------------------------------------------- SETTINGS
static void build_settings()
{
    lv_obj_t *scr = mk_screen();
    lv_obj_add_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    mk_header(scr, "Settings", [](lv_event_t *) {
        store_save_settings();
        show(s_settings_return);
    });

    // Wi-Fi card
    lv_obj_t *wc = mk_card(scr);
    mk_section(wc, "WI-FI");
    w.set_wifi_lbl = mk_label(wc, "", &lv_font_montserrat_12, C_TEXT);
    lv_obj_set_width(w.set_wifi_lbl, LV_PCT(100));
    lv_label_set_long_mode(w.set_wifi_lbl, LV_LABEL_LONG_DOT);
    w.set_ip_lbl = mk_label(wc, "", &lv_font_montserrat_12, C_MUTED);
    lv_obj_t *wb = mk_btn(
        wc, LV_SYMBOL_WIFI "  Choose network",
        [](lv_event_t *) {
            s_wifi_return = SCR_SETTINGS;
            show(SCR_WIFI);
        },
        nullptr, BTN_NORMAL, LV_PCT(100), 36);
    lv_obj_set_style_text_font(wb, &lv_font_montserrat_12, 0);

    // Audio path selector, at the top under the network card. Opus Audio is the default.
    lv_obj_t *auc = mk_card(scr);
    mk_section(auc, "AUDIO");
    {
        static const char *const audio_l[] = {"Opus Audio", "Mumble Audio"};
        bool opus = store_radio_audio();
        for (int i = 0; i < 2; i++) {
            lv_obj_t *b = mk_seg(
                auc, audio_l[i],
                [](lv_event_t *e) {
                    lv_obj_t *b = lv_event_get_target(e);
                    int idx = (int)(intptr_t)lv_obj_get_user_data(b);
                    if (idx == 0) {
                        audio_select(AUDIO_SRC_K4);
                        station_mumble_disconnect();
                    } else {
                        open_mumble_from_settings();
                        return;
                    }
                    bool is_opus = store_radio_audio();
                    set_checked(w.set_aud_opus, is_opus);
                    set_checked(w.set_aud_mumble, !is_opus);
                },
                LV_PCT(100), 32);
            lv_obj_set_style_text_font(b, &lv_font_montserrat_12, 0);
            lv_obj_set_user_data(b, (void *)(intptr_t)i);
            if ((i == 0) == opus) lv_obj_add_state(b, LV_STATE_CHECKED);
            if (i == 0) {
                w.set_aud_opus = b;
            } else {
                w.set_aud_mumble = b;
            }
        }
    }

    // K4 radio card
    lv_obj_t *kc = mk_card(scr);
    mk_section(kc, "RADIO");
    {
        char u[64];
        const char *ip = s_gallery ? "192.168.88.210" : (wifi_mgr_connected() ? wifi_mgr_ip() : "(no Wi-Fi)");
        snprintf(u, sizeof(u), "Station setup:\nhttp://%s", ip);
        lv_obj_t *ul = mk_label(kc, u, &lv_font_montserrat_12, C_MUTED);
        lv_obj_set_width(ul, LV_PCT(100));
        lv_label_set_long_mode(ul, LV_LABEL_LONG_WRAP);
    }
    if (rsp::active()) {
        // Pick another radio at the station and stay in the session. Without a session
        // the station has not sent its radio list yet: the button is off with a hint.
        k4::State st;
        snap_k4(st);
        bool live = st.status != k4::Status::IDLE && st.status != k4::Status::NO_CONFIG;
        lv_obj_t *sb = mk_btn(kc, LV_SYMBOL_LIST "  Select Radio",
                              [](lv_event_t *) { open_pick_live(SCR_SETTINGS); }, nullptr, BTN_NORMAL,
                              LV_PCT(100), 36);
        if (!live) {
            lv_obj_t *sl = lv_obj_get_child(sb, 0);
            add_off_style(sb, sl);
            set_disabled(sb, true);
            set_disabled(sl, true);
            lv_obj_t *hint = mk_label(kc, "Connect first to choose a radio.", &lv_font_montserrat_12, C_MUTED);
            lv_obj_set_width(hint, LV_PCT(100));
            lv_label_set_long_mode(hint, LV_LABEL_LONG_WRAP);
        }
    }
    mk_btn(
        kc, LV_SYMBOL_EDIT "  CW macros",
        [](lv_event_t *) {
            s_radioset_return = SCR_SETTINGS;
            show(SCR_RADIOSET);
        },
        nullptr, BTN_NORMAL, LV_PCT(100), 36);
    if (store_relay().use_relay) {
        mk_section(kc, "STATION CONTROL");
        mk_btn(kc, LV_SYMBOL_GPS "  Rotator map", [](lv_event_t *) { rsp::peripherals_get(); show(SCR_ROTOR); },
               nullptr, BTN_NORMAL, LV_PCT(100), 36);
        mk_btn(kc, LV_SYMBOL_SETTINGS "  Amplifier", [](lv_event_t *) { rsp::peripherals_get(); show(SCR_AMP); },
               nullptr, BTN_NORMAL, LV_PCT(100), 36);
        mk_btn(kc, LV_SYMBOL_POWER "  Power Control",
               [](lv_event_t *) {
                   s_power_from_pick = false;
                   s_power_check = false;
                   rsp::peripherals_get();
                   show(SCR_POWER);
               },
               nullptr, BTN_NORMAL, LV_PCT(100), 36);
    }

    // Audio card
    lv_obj_t *ac = mk_card(scr);
    mk_section(ac, "RECEIVE AUDIO");
    if (!store_relay().use_relay) {
        auto mk_choice_row = [](lv_obj_t *p, const char *const *labels, int n, int cur, lv_event_cb_t cb) {
            lv_obj_t *row = mk_box(p, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
            lv_coord_t bw = (CW - 20 - (n - 1) * 4) / n;
            for (int i = 0; i < n; i++) {
                lv_obj_t *b = mk_seg(row, labels[i], cb, bw, 32);
                lv_obj_set_style_text_font(b, &lv_font_montserrat_12, 0);
                lv_obj_set_user_data(b, (void *)(intptr_t)i);
                if (i == cur) lv_obj_add_state(b, LV_STATE_CHECKED);
            }
            return row;
        };
        mk_section(ac, "RADIO RECEIVER");
        static const char *const ch_l[] = {"Both", "Main", "Sub"};
        mk_choice_row(ac, ch_l, 3, store_audio().k4_chan, [](lv_event_t *e) {
            lv_obj_t *b = lv_event_get_target(e);
            store_audio_mut().k4_chan = (uint8_t)(intptr_t)lv_obj_get_user_data(b);
            store_save_audio();
            lv_obj_t *row = lv_obj_get_parent(b);
            for (uint32_t k = 0; k < lv_obj_get_child_cnt(row); k++) lv_obj_clear_state(lv_obj_get_child(row, k), LV_STATE_CHECKED);
            lv_obj_add_state(b, LV_STATE_CHECKED);
        });
        {
            lv_obj_t *gr = mk_roller_row(ac, "RADIO GAIN");
            lv_obj_t *gp = mk_roller_pill(gr, store_audio().k4_gain, 1, 8, 1, "x", "", false, 1, false, 60, 30);
            roller_on_change(gp, [](int v) { store_audio_mut().k4_gain = (uint8_t)v; });
            roller_on_release(gp, [] { store_save_audio(); });
        }
    }
    {
        lv_obj_t *vr = mk_roller_row(ac, "VOLUME");
        lv_obj_t *vp = mk_roller_pill(vr, store_settings().volume, 0, 100, 1, "", "%", false, 1, false, 60, 30);
        roller_on_change(vp, [](int v) {
            store_settings_mut().volume = (uint8_t)v;
            audio_set_volume((uint8_t)v);
        });
        roller_on_release(vp, [] { audio_beep(880, 120); });
    }

    mk_section(ac, "RECEIVE LEVEL");
    w.set_rx_bar = lv_bar_create(ac);
    lv_obj_set_size(w.set_rx_bar, LV_PCT(100), 8);
    lv_bar_set_range(w.set_rx_bar, 0, 100);
    lv_obj_set_style_bg_color(w.set_rx_bar, C_SURF2, 0);
    lv_obj_set_style_bg_color(w.set_rx_bar, C_ACCENT, LV_PART_INDICATOR);
    mk_btn(ac, LV_SYMBOL_BELL "  Test speaker", [](lv_event_t *) { audio_beep(660, 400); }, nullptr,
           BTN_NORMAL, LV_PCT(100), 34);

    // Microphone card: live level (after gain and EQ), gain, bass, treble. Saved on release.
    lv_obj_t *mc = mk_card(scr);
    mk_section(mc, "MIC LEVEL");
    w.set_mic_bar = lv_bar_create(mc);
    lv_obj_set_size(w.set_mic_bar, LV_PCT(100), 8);
    lv_bar_set_range(w.set_mic_bar, 0, 100);
    lv_obj_set_style_bg_color(w.set_mic_bar, C_SURF2, 0);
    lv_obj_set_style_bg_color(w.set_mic_bar, C_OK, LV_PART_INDICATOR);
    lv_obj_t *mh = mk_label(mc, "Hold the BOOT key to transmit while you set the level. Keep peaks out of the red.",
                            &lv_font_montserrat_12, C_MUTED);
    lv_obj_set_width(mh, LV_PCT(100));
    lv_label_set_long_mode(mh, LV_LABEL_LONG_WRAP);
    static const char *const mic_names[3] = {"MIC GAIN", "BASS", "TREBLE"};
    for (int k = 0; k < 3; k++) {
        const MicCfg &m = store_mic();
        int mn = k == 0 ? -10 : -16, mx = k == 0 ? 2 : 16; // gain is x 3 dB: -30 .. +6
        int val = k == 0 ? m.gain_db / 3 : k == 1 ? m.bass_db : m.treble_db;
        lv_obj_t *mr = mk_roller_row(mc, mic_names[k]);
        lv_obj_t *mp = mk_roller_pill(mr, val, mn, mx, 1, "", " dB", true, k == 0 ? 3 : 1, false, 60, 30);
        roller_on_change(mp, [k](int v) {
            MicCfg &mm = store_mic_mut();
            if (k == 0) mm.gain_db = (int8_t)(v * 3);
            else if (k == 1) mm.bass_db = (int8_t)v;
            else mm.treble_db = (int8_t)v;
            audio_set_mic(mm.gain_db, mm.bass_db, mm.treble_db);
        });
        roller_on_release(mp, [] { store_save_mic(); });
    }

    // Display card
    lv_obj_t *dc = mk_card(scr);
    {
        lv_obj_t *br = mk_roller_row(dc, "BRIGHT");
        lv_obj_t *bp = mk_roller_pill(br, store_settings().backlight, 64, 255, 1, "", "", false, 1, false, 60, 30);
        roller_on_change(bp, [](int v) {
            store_settings_mut().backlight = (uint8_t)v;
            board_set_backlight((uint8_t)v);
        });
    }

    auto mk_switch_row = [](lv_obj_t *p, const char *t, bool on, lv_event_cb_t cb) {
        lv_obj_t *row = mk_box(p, LV_FLEX_FLOW_ROW);
        lv_obj_set_height(row, 34);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        mk_label(row, t, &lv_font_montserrat_14, C_TEXT);
        lv_obj_t *sw = lv_switch_create(row);
        lv_obj_set_size(sw, 42, 24);
        lv_obj_set_style_bg_color(sw, C_SURF2, 0);
        lv_obj_set_style_bg_color(sw, C_ACCENT, (lv_style_selector_t)LV_PART_INDICATOR | LV_STATE_CHECKED);
        if (on) lv_obj_add_state(sw, LV_STATE_CHECKED);
        lv_obj_add_event_cb(sw, cb, LV_EVENT_VALUE_CHANGED, nullptr);
    };
    mk_switch_row(dc, "Flip screen", store_settings().flip, [](lv_event_t *e) {
        bool on = lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED);
        store_settings_mut().flip = on;
        store_save_settings();
        display_set_flip(on);
    });
    mk_switch_row(dc, "Latch PTT", store_settings().latch_ptt, [](lv_event_t *e) {
        store_settings_mut().latch_ptt = lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED);
        store_save_settings();
    });

    lv_obj_t *ab = mk_label(scr, APP_TITLE_TOP " " APP_TITLE_MAIN "\nRemote radio + Mumble  -  v2.1", &lv_font_montserrat_12,
                            lv_color_hex(0x5B6375));
    lv_obj_set_width(ab, LV_PCT(100));
    lv_obj_set_style_text_align(ab, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_pad_ver(ab, 6, 0);
    go(scr);
}

// ---------------------------------------------------------------- WI-FI
static WifiScanEntry s_scan[WIFI_SCAN_MAX];
static volatile int s_scan_n = -1;        // -1 = scanning / no result yet, >=0 done
static volatile bool s_scan_busy = false; // a scan task is running
static int s_scan_shown = -2;
static char s_wifi_pick[33];

static void scan_task(void *)
{
    int n = wifi_mgr_scan(s_scan, WIFI_SCAN_MAX);
    s_scan_n = n;
    s_scan_busy = false;
    vTaskDelete(nullptr);
}

static void start_scan()
{
    if (s_scan_busy) return; // one scan at a time
    s_scan_busy = true;
    s_scan_n = -1;
    s_scan_shown = -2;
    if (xTaskCreate(scan_task, "scan", 6144, nullptr, 3, nullptr) != pdPASS) {
        s_scan_busy = false;
        s_scan_n = 0;
    }
}

static void wifi_pick_cb(lv_event_t *e)
{
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    strlcpy(s_wifi_pick, s_scan[i].ssid, sizeof(s_wifi_pick));
    char t[64];
    snprintf(t, sizeof(t), "Password: %s", s_wifi_pick);
    const char *init = strcmp(store_settings().wifi_ssid, s_wifi_pick) == 0 ? store_settings().wifi_pass : "";
    open_text(t, init, true, false, 64, [](const char *pw) {
        Settings &st = store_settings_mut();
        strlcpy(st.wifi_ssid, s_wifi_pick, sizeof(st.wifi_ssid));
        strlcpy(st.wifi_pass, pw, sizeof(st.wifi_pass));
        store_save_settings();
        wifi_mgr_connect(st.wifi_ssid, st.wifi_pass);
    });
}

static void wifi_rebuild_list()
{
    lv_obj_clean(w.wifi_list);
    lv_obj_set_flex_align(w.wifi_list, LV_FLEX_ALIGN_START, s_scan_n < 0 ? LV_FLEX_ALIGN_CENTER : LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START);
    if (s_scan_n < 0) {
        mk_spacer(w.wifi_list, 30);
        lv_obj_t *sp = lv_spinner_create(w.wifi_list, 1000, 60);
        lv_obj_set_size(sp, 36, 36);
        lv_obj_set_style_arc_color(sp, C_ACCENT, LV_PART_INDICATOR);
        lv_obj_set_style_arc_color(sp, C_SURF2, 0);
        lv_obj_set_style_arc_width(sp, 4, 0);
        lv_obj_set_style_arc_width(sp, 4, LV_PART_INDICATOR);
        return;
    }
    if (s_scan_n == 0) mk_label(w.wifi_list, "No networks found", &lv_font_montserrat_12, C_MUTED);
    for (int i = 0; i < s_scan_n; i++) {
        bool cur = s_gallery ? i == 0 : strcmp(s_scan[i].ssid, store_settings().wifi_ssid) == 0;
        lv_obj_t *row = lv_obj_create(w.wifi_list);
        lv_obj_remove_style_all(row);
        lv_obj_add_style(row, &st_card, 0);
        lv_obj_add_style(row, &st_btn_pr, LV_STATE_PRESSED);
        if (cur) lv_obj_set_style_border_color(row, C_ACCENT, 0);
        lv_obj_set_size(row, LV_PCT(100), 44);
        lv_obj_set_style_pad_all(row, 0, 0);
        lv_obj_set_style_pad_hor(row, 10, 0);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(row, wifi_pick_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        lv_obj_t *nm = mk_label(row, s_scan[i].ssid, &lv_font_montserrat_14, C_TEXT);
        lv_obj_set_flex_grow(nm, 1);
        lv_label_set_long_mode(nm, LV_LABEL_LONG_DOT);
        int r = s_scan[i].rssi;
        lv_color_t c = r > -60 ? C_OK : (r > -75 ? C_WARN : C_DANGER);
        mk_label(row, LV_SYMBOL_WIFI, &lv_font_montserrat_12, c);
    }
}

static void build_wifi()
{
    lv_obj_t *scr = mk_screen();
    mk_header(scr, "Wi-Fi", [](lv_event_t *) { show(s_wifi_return); }, LV_SYMBOL_REFRESH, [](lv_event_t *) {
        start_scan();
    });
    w.wifi_status = mk_label(scr, "", &lv_font_montserrat_12, C_MUTED);
    lv_obj_set_width(w.wifi_status, LV_PCT(100));
    lv_label_set_long_mode(w.wifi_status, LV_LABEL_LONG_DOT);
    w.wifi_list = lv_obj_create(scr);
    lv_obj_remove_style_all(w.wifi_list);
    lv_obj_set_width(w.wifi_list, LV_PCT(100));
    lv_obj_set_flex_grow(w.wifi_list, 1);
    lv_obj_set_flex_flow(w.wifi_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(w.wifi_list, 6, 0);
    lv_obj_set_scroll_dir(w.wifi_list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(w.wifi_list, LV_SCROLLBAR_MODE_OFF);
    if (!s_gallery) start_scan(); // no-op if a scan is already running
    s_scan_shown = -2;
    go(scr);
}

// ---------------------------------------------------------------- K4 RADIO PAGE
// Layout (top to bottom): header, M/S + mode + RIT, frequency, tuning dial,
// Mumble PTT, CW/SSB, six CW macros, CW speed.
static int s_rx = 0;      // active VFO: 0 = main (A), 1 = sub (B)
static k4::State s_k4;    // last snapshot (updated by the UI timer and locally while tuning)
static float s_dial_last_ang = 0, s_dial_acc = 0, s_dial_vis = -90;
static uint32_t s_dial_last_ms = 0;
static const float DIAL_DEG_PER_STEP = 10.0f; // 36 steps per turn

// Frequency layout "DD.DDD.DDD": char index for each tuning step n (1 Hz .. 100 kHz)
static const int kStepDigit[6] = {9, 8, 7, 5, 4, 3};

static uint32_t s_connect_watch = 0; // when Connect was pressed, 0 = not watching (Morse result)

// Short name of the radio this stick is set up for: the station's model through the relay
// ("IC-7610"), "K4" when connected straight to a K4, "Radio" while not known yet.
static std::string radio_short(const k4::State &st)
{
    if (!st.relay) return "K4";
    std::string nm = st.radio;
    size_t sp = nm.find(' ');
    if (sp != std::string::npos) nm = nm.substr(sp + 1);
    return nm.empty() ? "Radio" : nm;
}

// The station's Mumble server (radio audio). Joined by Connect, left by Bye.
static void station_mumble_connect()
{
    const StationCfg &sc = store_station();
    if (!sc.mumble.host[0]) return;
    if (store_relay().use_relay && store_station_audio()) return; // audio comes from the station
    ServerCfg m = station_mumble_cfg();
    UiSnapshot ms;
    snap_mumble(ms, false);
    if (ms.conn != AppConn::IDLE && ms.conn != AppConn::FAILED && ms.server_name == m.name) return;
    mumble_app_connect(m);
}

static void station_mumble_disconnect()
{
    const StationCfg &sc = store_station();
    if (!sc.mumble.host[0]) return;
    UiSnapshot ms;
    snap_mumble(ms, false);
    if (ms.conn != AppConn::IDLE && ms.server_name == sc.mumble.name) mumble_app_disconnect();
}

static void open_radio_cb(lv_event_t *) { show(SCR_RADIO); }

// Settings: choosing Mumble Audio always opens the Mumble server page. The station's own
// server is the first entry in the list; connect to it there, pick a channel, then return
// to Settings from the session (or from the server list's back arrow).
static void open_mumble_from_settings()
{
    audio_select(AUDIO_SRC_MUMBLE);
    s_mumble_return = SCR_SETTINGS;
    show(SCR_HOME);
}

// RIT / SPLIT button state machine:
//   RIT off  -> press: RIT on (the tuning dial moves the RIT offset)
//   RIT on   -> press: SPLIT (RX on VFO B, TX on VFO A; dial tunes the RX VFO)
//   SPLIT    -> press: swap VFO A and B (RX and TX frequencies and modes swap on the displays)
//   SPLIT    -> press: split off, RIT off, button back to RIT
enum RitState : uint8_t { RIT_OFF, RIT_ON, RIT_SPLIT, RIT_SPLIT_SWAPPED };
static RitState s_rit_state = RIT_OFF;
static bool s_rit_synced = false;
static const int RIT_MAX_HZ = 9990;
static uint32_t s_rit_cmd_ms = 0;
static int s_rit_cmd_hz = 0, s_rit_cmd_rx = -1;
static bool s_rit_cmd_on = false;

static int rit_clamp(int hz)
{
    if (hz > RIT_MAX_HZ) return RIT_MAX_HZ;
    if (hz < -RIT_MAX_HZ) return -RIT_MAX_HZ;
    return hz;
}

static bool rit_in_split() { return s_rit_state == RIT_SPLIT || s_rit_state == RIT_SPLIT_SWAPPED; }

// Send a RIT on/off state and offset. Keep the requested value visible until the radio echoes
// it, so a delayed echo cannot flicker back to the old value.
static void rit_command(int hz, bool on)
{
    hz = rit_clamp(hz);
    if (s_k4.rit_on[s_rx] != on) {
        s_k4.rit_on[s_rx] = on;
        k4::set_rit(s_rx, on);
    }
    s_k4.rit_hz[s_rx] = hz;
    k4::set_rit_offset(s_rx, hz);
    s_rit_cmd_ms = lv_tick_get() | 1;
    s_rit_cmd_hz = hz;
    s_rit_cmd_on = on;
    s_rit_cmd_rx = s_rx;
}

static void radio_rit_press()
{
    if (s_k4.status != k4::Status::ONLINE || s_k4.op_mode != 0) return;
    switch (s_rit_state) {
    case RIT_OFF:
        rit_command(rit_clamp(s_k4.rit_hz[s_rx]), true);
        s_rit_state = RIT_ON;
        break;
    case RIT_ON:
        rit_command(0, false); // split replaces RIT: RIT off and offset cleared
        k4::set_split(true);
        s_rit_state = RIT_SPLIT;
        break;
    case RIT_SPLIT:
        k4::swap_split();
        s_rit_state = RIT_SPLIT_SWAPPED;
        break;
    case RIT_SPLIT_SWAPPED:
    default:
        k4::set_split(false);
        rit_command(0, false);
        s_rit_state = RIT_OFF;
        break;
    }
    radio_update();
}

static void radio_apply_steps(int steps)
{
    if (steps == 0 || s_k4.status != k4::Status::ONLINE) return;
    uint32_t hz = k4::step_hz(s_k4.have_step[s_rx] ? s_k4.step[s_rx] : 2);
    if (!rit_in_split() && s_k4.rit_on[s_rx]) {
        int v = s_k4.rit_hz[s_rx] + steps * (int)hz;
        rit_command(v, true);
    } else if (s_k4.have_freq[s_rx]) {
        int64_t f = (int64_t)s_k4.freq[s_rx] + (int64_t)steps * hz;
        if (f < 100000) f = 100000;
        if (f > 54000000) f = 54000000;
        s_k4.freq[s_rx] = (uint64_t)f;
        k4::set_freq(s_rx, (uint64_t)f);
    }
}

// Radio page geometry: tuning dial diameter, meter bars (45% of the 172 px screen each)
static const lv_coord_t DIAL_SZ = 124;
static const lv_coord_t METER_W = 77, METER_H = 6, METER_FULL = 158;
static const lv_coord_t SM_H = 52;          // receive S-meter block: scale labels, ticks, bar, caption
static const float SM_S9 = 24.0f / 42.0f;   // where S9 sits on the S-meter scale (S9+60 at the right end)

static void dial_place_dot()
{
    if (!w.rad_dial_dot) return;
    const int R = DIAL_SZ / 2 - 15; // dial radius minus inset
    float a = s_dial_vis * (float)M_PI / 180.0f;
    lv_obj_align(w.rad_dial_dot, LV_ALIGN_CENTER, (lv_coord_t)(R * cosf(a)), (lv_coord_t)(R * sinf(a)));
}

static void dial_event_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    lv_obj_t *d = lv_event_get_target(e);
    lv_indev_t *in = lv_indev_get_act();
    if (!in) return;
    lv_point_t pt;
    lv_indev_get_point(in, &pt);
    lv_area_t a;
    lv_obj_get_coords(d, &a);
    float cx = (a.x1 + a.x2) / 2.0f, cy = (a.y1 + a.y2) / 2.0f;
    float dx = pt.x - cx, dy = pt.y - cy;
    if (dx * dx + dy * dy < 14 * 14) return; // dead zone at the centre: angle is meaningless
    float ang = atan2f(dy, dx) * 180.0f / (float)M_PI; // screen y grows down: + = clockwise
    uint32_t now = lv_tick_get();
    if (code == LV_EVENT_PRESSED) {
        s_dial_last_ang = ang;
        s_dial_last_ms = now;
        s_dial_acc = 0;
        return;
    }
    if (code != LV_EVENT_PRESSING) return;
    float delta = ang - s_dial_last_ang;
    if (delta > 180) delta -= 360;
    if (delta < -180) delta += 360;
    s_dial_last_ang = ang;
    uint32_t dt = now - s_dial_last_ms;
    s_dial_last_ms = now;
    s_dial_vis += delta;
    dial_place_dot();
    s_dial_acc += delta;
    int steps = (int)(s_dial_acc / DIAL_DEG_PER_STEP);
    if (steps == 0) return;
    s_dial_acc -= steps * DIAL_DEG_PER_STEP;
    // Spin acceleration: fast flicks cover more ground.
    float dps = dt ? fabsf(delta) * 1000.0f / dt : 0;
    int mult = dps > 900 ? 5 : (dps > 450 ? 2 : 1);
    radio_apply_steps(steps * mult);
}

static void radio_update();

static void radio_digit_cb(lv_event_t *e)
{
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    for (int n = 0; n < 6; n++)
        if (kStepDigit[n] == idx) {
            s_k4.step[s_rx] = n;
            s_k4.have_step[s_rx] = true;
            k4::set_step(s_rx, (uint8_t)n);
        }
    radio_update(); // show the new step without waiting for the UI timer
}

static void radio_macro_cb(lv_event_t *e)
{
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    if (s_k4.tx || s_k4.cw_busy) { // second tap = stop
        k4::abort_tx();
        return;
    }
    int txrx = s_k4.split ? 1 : 0;
    if (!k4::is_cw(s_k4.mode[txrx])) return;
    k4::send_cw(store_radio().macro[i]);
}

// Main K4 page (portrait 172 x 640), top to bottom:
//   logo | Mode / Band (captions above) | PTT (or FT8 / CW macros + speed)
//   | Panadapter | Main Sub RIT roller | frequency | meters | tuning dial | status + Bye + settings
static lv_obj_t *mk_row(lv_obj_t *p, lv_flex_align_t main_align)
{
    lv_obj_t *r = mk_box(p, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(r, main_align, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    return r;
}

static void station_mumble_disconnect();
static void audio_select(AudioSource src)
{
    if (store_relay().use_relay) {
        // relay radios: Opus straight from the station, or the station's Mumble server
        // (audio_path_watch() then rewires the stream and joins or leaves the Mumble server)
        bool opus = src == AUDIO_SRC_K4;
        if (store_station_audio() != opus) store_set_station_audio(opus);
        return;
    }
    if (store_audio().source != src) {
        store_audio_mut().source = src;
        store_save_audio();
        audio_play_flush();
    }
}

// Band button: tap = next band up, hold = next band down (wraps 6 m <-> 160 m).
// Uses the K4's BN command, so the radio restores each band's last frequency and mode.
static int s_band_shown = -2; // band the label is showing; -2 = nothing yet
static uint32_t s_band_hold_until = 0; // keep the requested band on the label until the radio confirms

static int s_band_req = -1;          // last band we asked the radio for
static int s_band_req_rx = -1;       // ... on which receiver
static uint32_t s_band_req_ms = 0;   // ... and when

static void radio_band_step(int dir)
{
    if (s_k4.status != k4::Status::ONLINE) return;
    int from_freq = s_k4.have_freq[s_rx] ? k4::band_of(s_k4.freq[s_rx]) : -1;
    int cur;
    // Step from what we last asked for while the radio is still catching up (quick taps),
    // or when its frequency is not inside a band edge we know (some band-stack entries
    // sit just outside them). Otherwise follow the radio.
    bool recent = s_band_req >= 0 && s_band_req_rx == s_rx && lv_tick_get() - s_band_req_ms < 4000;
    if (recent && from_freq != s_band_req) cur = s_band_req;
    else if (from_freq >= 0) cur = from_freq;
    else if (s_band_req >= 0 && s_band_req_rx == s_rx) cur = s_band_req;
    else cur = s_k4.band[s_rx];
    ESP_LOGI("ui", "band step %+d: freq %llu (band %d) req %d radio BN %d -> from %d", dir,
             (unsigned long long)s_k4.freq[s_rx], from_freq, s_band_req, s_k4.band[s_rx], cur);
    int next;
    if (cur < 0) {
        // outside the ham bands: go to the nearest band in the chosen direction
        uint64_t f = s_k4.freq[s_rx];
        next = dir > 0 ? 0 : k4::kNumBands - 1;
        if (dir > 0) {
            for (int i = 0; i < k4::kNumBands; i++)
                if (k4::kBands[i].lo > f) { next = i; break; }
        } else {
            for (int i = k4::kNumBands - 1; i >= 0; i--)
                if (k4::kBands[i].hi < f) { next = i; break; }
        }
    } else {
        next = (cur + dir + k4::kNumBands) % k4::kNumBands;
    }
    k4::set_band(s_rx, next);
    s_band_req = next;
    s_band_req_rx = s_rx;
    s_band_req_ms = lv_tick_get();
    s_band_shown = next;
    s_band_hold_until = lv_tick_get() + 1500;
    set_text(w.rad_band_lbl, k4::kBands[next].name);
}

// Mode button: cycles through the K4 modes (MD digits) and around again.
static const uint8_t kModeCycle[] = {1, 2, 3, 7, 6, 9, 5, 4}; // LSB USB CW CW-R DATA DATA-R AM FM
static const int kNumModes = sizeof(kModeCycle) / sizeof(kModeCycle[0]);
static uint32_t s_mode_hold_until = 0; // show the requested mode until the radio confirms

// The mode as the radio names it: the station's label through the relay, else the K4's.
static const char *mode_text(const k4::State &st, int rx)
{
    if (st.relay && st.mode_lbl[rx][0]) return st.mode_lbl[rx];
    return k4::mode_name(st.mode[rx]);
}

static void radio_mode_step(int dir)
{
    if (s_k4.status != k4::Status::ONLINE) return;
    if (s_k4.relay) { // the station radio's own mode list (RTTY, PSK, FSK... as it has them)
        rsp::mode_step(dir);
        snap_k4(s_k4);
        s_mode_hold_until = lv_tick_get() + 1500;
        const char *mt = mode_text(s_k4, 0);
        // FT8/FT4 is the last pair in the station's mode list: open its page when it confirms
        s_ft8_pending = !strcmp(mt, "FT8") || !strcmp(mt, "FT4");
        set_text(w.rad_mode_lbl, mt);
        audio_morse(mt);
        return;
    }
    uint8_t cur = s_k4.mode[s_rx];
    int idx = -1;
    for (int i = 0; i < kNumModes; i++)
        if (kModeCycle[i] == cur) idx = i;
    int next = idx < 0 ? 0 : (idx + dir + kNumModes) % kNumModes;
    uint8_t md = kModeCycle[next];
    k4::set_mode(s_rx, md);
    s_k4.mode[s_rx] = md;
    s_mode_hold_until = lv_tick_get() + 1500;
    set_text(w.rad_mode_lbl, k4::mode_name(md));
    audio_morse(k4::mode_name(md)); // the new mode, as the button shows it
    s_ft8_pending = false;          // a direct K4 has no FT8 page
}

// ---------------------------------------------------------------- FT8 / FT4 PAGE
// Landscape 640 x 172. The station does the timing, the QSO sequence and the ADIF log;
// the stick draws the last five decodes, the last five transmitted lines and the controls.
static bool s_ft8_even = true;
static int s_ft8_band_idx = 0;
static uint32_t s_ft8_band_hold = 0;
static bool s_ft8_def_loaded = false;
static char s_ft8_def_grid[8] = "";
static int s_ft8_def_hz = 1500;
static int s_ft8_def_retries = 5;
static bool s_ft8_def_autolog = true;
static bool s_ft8_def_need_grid = false;
static bool s_ft8_def_bad_grid = false;
static char s_ft8_last_tx[24] = "";
static char s_ft8_txlog[5][32];
static int s_ft8_txlog_n = 0;
static char s_ft8_qso_last[12] = "";

static void ft8_fmt_hz(char *b, size_t n, uint64_t hz)
{
    snprintf(b, n, "%u.%03u.%03u", (unsigned)(hz / 1000000ULL), (unsigned)((hz / 1000) % 1000),
             (unsigned)(hz % 1000));
}

static int ft8_band_lookup(const rsp::Ft8State &s, const char *id)
{
    if (!id || !id[0]) return -1;
    for (int i = 0; i < s.nbands; i++)
        if (!strcmp(s.bands[i].id, id)) return i;
    return -1;
}

// Maidenhead grid: two field letters A-R, two square digits, optional two subsquare letters A-X.
static bool ft8_grid_ok(const char *g)
{
    size_t n = g ? strlen(g) : 0;
    if (n != 4 && n != 6) return false;
    auto up = [](char c) { return (c >= 'a' && c <= 'z') ? (char)(c - 32) : c; };
    if (up(g[0]) < 'A' || up(g[0]) > 'R' || up(g[1]) < 'A' || up(g[1]) > 'R') return false;
    if (g[2] < '0' || g[2] > '9' || g[3] < '0' || g[3] > '9') return false;
    if (n == 6 && (up(g[4]) < 'A' || up(g[4]) > 'X' || up(g[5]) < 'A' || up(g[5]) > 'X')) return false;
    return true;
}

static void ft8_txlog_add(const char *line)
{
    if (!line || !line[0]) return;
    if (s_ft8_txlog_n > 0 && !strcmp(line, s_ft8_txlog[(s_ft8_txlog_n + 4) % 5])) return;
    strlcpy(s_ft8_txlog[s_ft8_txlog_n % 5], line, sizeof(s_ft8_txlog[0]));
    s_ft8_txlog_n++;
}

static void ft8_ft8_cb(lv_event_t *) { rsp::ft8_set_mode(false); }
static void ft8_ft4_cb(lv_event_t *) { rsp::ft8_set_mode(true); }

static void ft8_band_cb(lv_event_t *)
{
    rsp::Ft8State s;
    snap_ft8(s);
    if (s.nbands <= 0) return;
    int idx = s_ft8_band_idx;
    if (idx < 0 || idx >= s.nbands) idx = 0;
    idx = (idx + 1) % s.nbands;
    s_ft8_band_idx = idx;
    s_ft8_band_hold = lv_tick_get() + 3000;
    rsp::ft8_band(idx);
    set_text(lv_obj_get_child(w.ft8_band, 0), s.bands[idx].id);
}

static void ft8_row_cb(lv_event_t *e)
{
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    rsp::Ft8State s;
    snap_ft8(s);
    if (i < 0 || i >= s.nmsg || !s.msg[i].call[0]) return;
    if (!ft8_grid_ok(s.grid)) {
        // No valid grid: the station would refuse the call. Show where to set it.
        s_ft8_def_need_grid = true;
        s_ft8_def_bad_grid = false;
        s_ft8_def_loaded = false;
        show(SCR_FT8DEF);
        return;
    }
    if (!s_ft8_tx_on) {
        s_ft8_tx_on = true;
        rsp::ft8_enable_tx(true);
        s_ft8_tx_pending_until = lv_tick_get() + 6000;
    }
    rsp::ft8_call(s.msg[i].call, (float)s.msg[i].hz, s.msg[i].snr);
    s_ft8_txlog_n = 0;
    memset(s_ft8_txlog, 0, sizeof(s_ft8_txlog));
    snprintf(s_ft8_txlog[0], sizeof(s_ft8_txlog[0]), "QSO %s", s.msg[i].call);
    s_ft8_txlog_n = 1;
    strlcpy(s_ft8_qso_last, s.msg[i].call, sizeof(s_ft8_qso_last));
    s_ft8_last_tx[0] = 0;
}

static void ft8_en_cb(lv_event_t *)
{
    s_ft8_tx_on = !s_ft8_tx_on;
    rsp::ft8_enable_tx(s_ft8_tx_on);
    s_ft8_tx_pending_until = lv_tick_get() + (s_ft8_tx_on ? 6000 : 1500);
}

static void ft8_p1_cb(lv_event_t *)
{
    s_ft8_even = true;
    rsp::ft8_period(true);
}

static void ft8_p2_cb(lv_event_t *)
{
    s_ft8_even = false;
    rsp::ft8_period(false);
}

static void ft8_cq_cb(lv_event_t *)
{
    rsp::Ft8State s;
    snap_ft8(s);
    if (!ft8_grid_ok(s.grid)) {
        s_ft8_def_need_grid = true;
        s_ft8_def_bad_grid = false;
        s_ft8_def_loaded = false;
        show(SCR_FT8DEF);
        return;
    }
    if (!s_ft8_tx_on) {
        s_ft8_tx_on = true;
        rsp::ft8_enable_tx(true);
        s_ft8_tx_pending_until = lv_tick_get() + 6000;
    }
    rsp::ft8_cq();
}

static void ft8_stop_cb(lv_event_t *)
{
    rsp::ft8_abort();
    s_ft8_tx_on = false;
    s_ft8_tx_pending_until = 0;
}

static void ft8_defaults_cb(lv_event_t *)
{
    s_ft8_def_need_grid = false;
    s_ft8_def_bad_grid = false;
    s_ft8_def_loaded = false; // take the station's saved values when the page opens
    show(SCR_FT8DEF);
}

static void ft8_update()
{
    rsp::Ft8State s;
    snap_ft8(s);
    snap_k4(s_k4);
    bool online = s_k4.status == k4::Status::ONLINE && s.active;
    char b[64];

    set_checked(w.ft8_mode8, s.mode == 1);
    set_checked(w.ft8_mode4, s.mode == 2);
    set_disabled(w.ft8_mode8, !online);
    set_disabled(w.ft8_mode4, !online);

    if (s_k4.have_freq[0]) ft8_fmt_hz(b, sizeof(b), s_k4.freq[0]);
    else strlcpy(b, "--.---.---", sizeof(b));
    set_text(w.ft8_dial, b);
    if (s.slot_ms_left) snprintf(b, sizeof(b), "%us", (unsigned)((s.slot_ms_left + 999) / 1000));
    else b[0] = 0;
    set_text(w.ft8_slot, b);
    snprintf(b, sizeof(b), "LOG %d", s.log_count);
    set_text(w.ft8_log, b);

    if ((int32_t)(lv_tick_get() - s_ft8_band_hold) >= 0) {
        const char *bid = s_k4.band[0] >= 0 ? k4::kBands[s_k4.band[0]].name : "";
        int idx = ft8_band_lookup(s, bid);
        if (idx >= 0) s_ft8_band_idx = idx;
    }
    if (s.nbands > 0 && s_ft8_band_idx >= 0 && s_ft8_band_idx < s.nbands)
        set_text(lv_obj_get_child(w.ft8_band, 0), s.bands[s_ft8_band_idx].id);
    set_disabled(w.ft8_band, !online || s.nbands == 0);
    set_disabled(w.ft8_def, !s.supported);

    if (s.slot[0]) {
        const char *t = strchr(s.slot, 'T');
        if (t && strlen(t) >= 9) snprintf(b, sizeof(b), "RX %.8s", t + 1);
        else snprintf(b, sizeof(b), "RX %.5s", s.slot);
    } else {
        strlcpy(b, "RX", sizeof(b));
    }
    set_text(w.ft8_rx_hdr, b);

    for (int i = 0; i < 5; i++) {
        if (i < s.nmsg) {
            snprintf(b, sizeof(b), "%-18s %+3d %4d", s.msg[i].text, s.msg[i].snr, s.msg[i].hz);
            set_text(w.ft8_rx_lbl[i], b);
            lv_obj_set_style_text_color(w.ft8_rx_lbl[i], s.msg[i].cq ? C_WARN : C_TEXT, 0);
        } else {
            set_text(w.ft8_rx_lbl[i], "");
        }
    }

    if (s.tx_text[0] && strcmp(s.tx_text, s_ft8_last_tx) != 0) {
        strlcpy(s_ft8_last_tx, s.tx_text, sizeof(s_ft8_last_tx));
        char line[32];
        snprintf(line, sizeof(line), "> %s", s.tx_text);
        ft8_txlog_add(line);
    }
    if (s.qso_call[0] && strcmp(s.qso_call, s_ft8_qso_last) != 0) {
        strlcpy(s_ft8_qso_last, s.qso_call, sizeof(s_ft8_qso_last));
        s_ft8_txlog_n = 0;
        memset(s_ft8_txlog, 0, sizeof(s_ft8_txlog));
        if (s.qso_call[0]) {
            char line[32];
            snprintf(line, sizeof(line), "QSO %s", s.qso_call);
            ft8_txlog_add(line);
        }
        s_ft8_last_tx[0] = 0;
    }
    int start = s_ft8_txlog_n > 5 ? s_ft8_txlog_n - 5 : 0;
    for (int i = 0; i < 5; i++) {
        int k = start + i;
        set_text(w.ft8_tx_lbl[i], k < s_ft8_txlog_n ? s_ft8_txlog[k % 5] : "");
    }
    if (s.qso_call[0]) snprintf(b, sizeof(b), "%s  %s  %d", s.qso_call, s.qso_stage, s.qso_tries);
    else strlcpy(b, "tap a station to call", sizeof(b));
    set_text(w.ft8_qso, b);

    bool pending = (int32_t)(s_ft8_tx_pending_until - lv_tick_get()) > 0;
    if (!pending && s.tx_enabled != s_ft8_tx_on) s_ft8_tx_on = s.tx_enabled;
    set_checked(w.ft8_en, s_ft8_tx_on);
    set_text(lv_obj_get_child(w.ft8_en, 0), s_ft8_tx_on ? "TX ENABLED" : "ENABLE TX");
    set_disabled(w.ft8_en, !online);
    set_checked(w.ft8_p1, s.even);
    set_checked(w.ft8_p2, !s.even);
    s_ft8_even = s.even;
    set_disabled(w.ft8_p1, !online);
    set_disabled(w.ft8_p2, !online);
    set_disabled(w.ft8_cq, !online);
    set_disabled(w.ft8_stop, !online);

    const char *note = s.note[0] ? s.note : (!s.clock_ok ? "Check the station clock" : s.tx_now ? "TRANSMITTING" : "");
    set_text(w.ft8_note, note);
    lv_obj_set_style_text_color(w.ft8_note, s.note[0] ? C_WARN : s.tx_now ? C_DANGER : C_MUTED, 0);
    set_text(w.ft8_status, s.active ? (s.tx_now ? "TX" : "RX") : "FT8 OFF");
    lv_obj_set_style_text_color(w.ft8_status, s.tx_now ? C_DANGER : C_MUTED, 0);
}

static void ft8d_refresh()
{
    set_text(lv_obj_get_child(w.ft8d_grid, 0), s_ft8_def_grid[0] ? s_ft8_def_grid : "(not set)");
    char b[16];
    snprintf(b, sizeof(b), "%d", s_ft8_def_hz);
    set_text(w.ft8d_hz_lbl, b);
    snprintf(b, sizeof(b), "%d", s_ft8_def_retries);
    set_text(w.ft8d_retry_lbl, b);
    set_text(w.ft8d_auto_lbl, s_ft8_def_autolog ? "AUTO LOG ON" : "AUTO LOG OFF");
    set_checked(w.ft8d_auto, s_ft8_def_autolog);
    const char *acct = store_account();
    char line[64];
    if (acct && acct[0]) snprintf(line, sizeof(line), "MY CALL %s (station account)", acct);
    else strlcpy(line, "MY CALL: station account", sizeof(line));
    set_text(w.ft8d_call, line);
    if (s_ft8_def_bad_grid) {
        set_text(w.ft8d_msg, "Grid must be like EN19 or EN19KV.");
        lv_obj_set_style_text_color(w.ft8d_msg, C_WARN, 0);
    } else if (s_ft8_def_need_grid || !ft8_grid_ok(s_ft8_def_grid)) {
        set_text(w.ft8d_msg, "Tap MY GRID, type your grid, then tap Save.");
        lv_obj_set_style_text_color(w.ft8d_msg, C_WARN, 0);
    } else {
        set_text(w.ft8d_msg, "Messages are automatic. The first 4 grid characters go on air.");
        lv_obj_set_style_text_color(w.ft8d_msg, C_MUTED, 0);
    }
}

static void ft8d_grid_cb(lv_event_t *)
{
    // The keyboard is a portrait page; come back to the landscape defaults page after it.
    display_set_landscape(false);
    s_instant = true;
    open_text("My grid", s_ft8_def_grid, false, false, 6, [](const char *v) {
        size_t n = 0;
        for (const char *p = v; *p && n < 6; p++) {
            char c = *p;
            if (c >= 'a' && c <= 'z') c -= 32;
            if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) s_ft8_def_grid[n++] = c;
        }
        s_ft8_def_grid[n] = 0;
        s_ft8_def_bad_grid = false;
        if (ft8_grid_ok(s_ft8_def_grid)) s_ft8_def_need_grid = false;
    });
}

static void ft8d_hz_cb(lv_event_t *e)
{
    int d = (int)(intptr_t)lv_event_get_user_data(e);
    s_ft8_def_hz += d * 50;
    if (s_ft8_def_hz < 200) s_ft8_def_hz = 200;
    if (s_ft8_def_hz > 2900) s_ft8_def_hz = 2900;
    ft8d_refresh();
}

static void ft8d_retry_cb(lv_event_t *e)
{
    int d = (int)(intptr_t)lv_event_get_user_data(e);
    s_ft8_def_retries += d;
    if (s_ft8_def_retries < 1) s_ft8_def_retries = 1;
    if (s_ft8_def_retries > 10) s_ft8_def_retries = 10;
    ft8d_refresh();
}

static void ft8d_auto_cb(lv_event_t *e)
{
    s_ft8_def_autolog = lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED);
    ft8d_refresh();
}

static void ft8d_save_cb(lv_event_t *)
{
    size_t n = strlen(s_ft8_def_grid);
    if (n == 0) {
        s_ft8_def_need_grid = true;
        s_ft8_def_bad_grid = false;
        ft8d_refresh();
        return;
    }
    if (!ft8_grid_ok(s_ft8_def_grid)) {
        s_ft8_def_bad_grid = true;
        ft8d_refresh();
        return;
    }
    s_ft8_def_need_grid = s_ft8_def_bad_grid = false;
    rsp::ft8_defaults(s_ft8_def_grid, s_ft8_def_hz, s_ft8_def_retries, s_ft8_def_autolog);
    show(SCR_FT8);
}

static void ft8d_cancel_cb(lv_event_t *)
{
    s_ft8_def_need_grid = s_ft8_def_bad_grid = false;
    show(SCR_FT8);
}

// Main / Sub: the radio always operates on VFO A (main receiver, transmit VFO). Choosing the
// other VFO swaps ALL of A and B on the radio (AB5), so its band, mode and so on follow the
// choice - like the A/B key on the front panel. The stick then tunes and shows VFO A.
static int s_vfo_sel = 0;              // 0 = Main is in VFO A, 1 = Sub is in VFO A
static uint32_t s_vfo_session = 0;     // K4 session the selection belongs to

static void vfo_track_session()
{
    uint32_t sid = k4::session_id();
    if (sid != s_vfo_session) { // new connection: the radio is as the front panel left it
        s_vfo_session = sid;
        s_vfo_sel = 0;
        s_rx = 0;
        s_rit_state = RIT_OFF;
        s_rit_synced = false;
        // forget anything the UI remembered from the previous session
        s_band_req = -1;
        s_band_shown = -2;
        s_band_hold_until = 0;
        s_mode_hold_until = 0;
    }
}

static void radio_select_vfo(int sel)
{
    vfo_track_session();
    if (rit_in_split()) return; // split mode swaps VFO A/B with the SPLT button
    snap_k4(s_k4);
    ESP_LOGI("ui", "VFO %s pressed (was %s): A %llu md%u | B %llu md%u | split %d", sel ? "Sub" : "Main",
             s_vfo_sel ? "Sub" : "Main", (unsigned long long)s_k4.freq[0], s_k4.mode[0],
             (unsigned long long)s_k4.freq[1], s_k4.mode[1], s_k4.split);
    if (sel == s_vfo_sel || s_k4.status != k4::Status::ONLINE) return;
    // Same band: swap frequencies only, the mode stays as it is (AB2).
    // Different band: swap everything, so the mode follows the VFO (AB5).
    // Band = the radio's own BN numbers when known (its band ranges are wider than the
    // ham allocations), otherwise the ham band edges.
    int ba = s_k4.band[0], bb = s_k4.band[1];
    if (ba < 0 || bb < 0) {
        ba = k4::band_of(s_k4.freq[0]);
        bb = k4::band_of(s_k4.freq[1]);
    }
    bool same_band = ba >= 0 && ba == bb;
    ESP_LOGI("ui", "VFO swap: band A %d, band B %d -> %s", ba, bb, same_band ? "AB2 (freq only)" : "AB5 (all)");
    k4::swap_ab(!same_band);
    snap_k4(s_k4);
    s_vfo_sel = sel;
    s_rx = 0;          // always operate on VFO A
    s_band_shown = -2; // refresh band/mode labels straight away
    s_mode_hold_until = 0;
    s_band_hold_until = 0;
    s_band_req = -1;
}

// Hot swap: open the radio picker without leaving the session. Leave FT8/FT4 first: a
// regular radio mode stops FT8 at the station and unkeys. Back returns to `from` (the
// radio page or Settings) and keeps the session.
static void open_pick_live(ScreenId from)
{
    rsp::ft8_exit();
    s_pick_return = from;
    s_power_check = false;
    rsp::refresh_radios();
    show(SCR_PICK);
}

static void radio_hotswap_cb(lv_event_t *) { open_pick_live(SCR_RADIO); }

static void build_radio()
{
    s_band_shown = -2;
    lv_obj_t *scr = mk_screen();
    lv_obj_set_style_pad_row(scr, 0, 0);
    lv_obj_set_style_pad_ver(scr, 6, 0);
    lv_obj_set_style_pad_hor(scr, 4, 0); // 164 px: the logo line needs 163
    lv_obj_set_flex_align(scr, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    snap_k4(s_k4);

    // ---- 1. logo line: icon, "RemoteStick" (blue), and in relay mode a Radio button
    // that opens the picker for a hot swap (the session stays up). With the button the
    // line has 164 px: 28 icon + 2 + 94 text (14 px) + 2 + 38 button = 164. The 16 px
    // title needs 106 px and clipped the last letter.
    const bool relay = rsp::active();
    lv_obj_t *hdr = mk_row(scr, relay ? LV_FLEX_ALIGN_SPACE_BETWEEN : LV_FLEX_ALIGN_CENTER);
    lv_obj_set_height(hdr, 32);
    lv_obj_set_style_pad_column(hdr, 2, 0);
    lv_obj_t *brand = mk_row(hdr, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_size(brand, LV_SIZE_CONTENT, 32);
    lv_obj_set_style_pad_column(brand, 2, 0);
    lv_obj_t *ic = lv_img_create(brand);
    lv_img_set_src(ic, &img_appicon_small);
    mk_label(brand, "RemoteStick", relay ? &lv_font_montserrat_14 : &lv_font_montserrat_16, lv_color_hex(0x38BDF8));
    if (relay) {
        lv_obj_t *radio_btn = mk_btn(hdr, "Radio", radio_hotswap_cb, nullptr, BTN_NORMAL, 38, 28);
        lv_obj_set_style_text_font(lv_obj_get_child(radio_btn, 0), &lv_font_montserrat_12, 0);
    }

    // ---- 2. Mode  Band with captions above. Tap = next, hold = previous.
    lv_obj_t *mr = mk_row(scr, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(mr, 12, 0);
    lv_obj_t *mode_col = mk_box(mr, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_width(mode_col, 76);
    lv_obj_set_flex_align(mode_col, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(mode_col, 2, 0);
    lv_obj_t *mode_cap = mk_label(mode_col, "Mode", &lv_font_montserrat_12, C_MUTED);
    lv_obj_set_style_text_letter_space(mode_cap, 1, 0);
    w.rad_mode_btn = mk_btn(mode_col, nullptr, nullptr, nullptr, BTN_NORMAL, 76, 34);
    w.rad_mode_lbl = mk_label(w.rad_mode_btn, "Mode", &lv_font_montserrat_14, C_TEXT);
    lv_obj_center(w.rad_mode_lbl);
    lv_obj_add_event_cb(w.rad_mode_btn, [](lv_event_t *) { radio_mode_step(+1); }, LV_EVENT_SHORT_CLICKED, nullptr);
    lv_obj_add_event_cb(w.rad_mode_btn, [](lv_event_t *) { radio_mode_step(-1); }, LV_EVENT_LONG_PRESSED, nullptr);
    lv_obj_t *band_col = mk_box(mr, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_width(band_col, 76);
    lv_obj_set_flex_align(band_col, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(band_col, 2, 0);
    lv_obj_t *band_cap = mk_label(band_col, "Band", &lv_font_montserrat_12, C_MUTED);
    lv_obj_set_style_text_letter_space(band_cap, 1, 0);
    w.rad_band = mk_btn(band_col, nullptr, nullptr, nullptr, BTN_NORMAL, 76, 34);
    w.rad_band_lbl = mk_label(w.rad_band, "Band", &lv_font_montserrat_14, C_TEXT);
    lv_obj_center(w.rad_band_lbl);
    lv_obj_add_event_cb(w.rad_band, [](lv_event_t *) { radio_band_step(+1); }, LV_EVENT_SHORT_CLICKED, nullptr);
    lv_obj_add_event_cb(w.rad_band, [](lv_event_t *) { radio_band_step(-1); }, LV_EVENT_LONG_PRESSED, nullptr);

    // ---- 5a. SSB block: push-to-talk (Mumble)
    const lv_coord_t BLK_H = 100; // CW block
    const lv_coord_t PTT_H = 72;  // push-to-talk (smaller, to make room for the S-meter scale)
    w.rad_ssb_blk = mk_box(scr, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_height(w.rad_ssb_blk, PTT_H);
    w.rad_ptt = lv_btn_create(w.rad_ssb_blk);
    lv_obj_remove_style_all(w.rad_ptt);
    lv_obj_set_size(w.rad_ptt, LV_PCT(100), PTT_H);
    lv_obj_set_style_radius(w.rad_ptt, 18, 0);
    lv_obj_set_style_bg_opa(w.rad_ptt, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(w.rad_ptt, lv_color_hex(0x1E1A3A), 0);
    lv_obj_set_style_bg_grad_color(w.rad_ptt, lv_color_hex(0x15132A), 0);
    lv_obj_set_style_bg_grad_dir(w.rad_ptt, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_border_width(w.rad_ptt, 2, 0);
    lv_obj_set_style_border_color(w.rad_ptt, C_ACCENT, 0);
    lv_obj_set_style_bg_color(w.rad_ptt, C_SURF, LV_STATE_DISABLED);
    lv_obj_set_style_bg_grad_color(w.rad_ptt, C_SURF, LV_STATE_DISABLED);
    lv_obj_set_style_border_color(w.rad_ptt, C_BORDER, LV_STATE_DISABLED);
    lv_obj_add_event_cb(w.rad_ptt, ses_ptt_cb, LV_EVENT_ALL, nullptr);
    lv_obj_clear_flag(w.rad_ptt, LV_OBJ_FLAG_SCROLL_ON_FOCUS);
    lv_obj_t *mic = lv_img_create(w.rad_ptt);
    w.rad_ptt_icon = mic;
    lv_img_set_src(mic, &img_mic);
    lv_obj_set_style_img_recolor(mic, lv_color_hex(0x5B6375), LV_STATE_DISABLED);
    lv_obj_set_style_img_recolor_opa(mic, LV_OPA_COVER, LV_STATE_DISABLED);
    lv_obj_align(mic, LV_ALIGN_TOP_MID, 0, 5);
    w.rad_ptt_lbl = mk_label(w.rad_ptt, "PUSH TO TALK", &lv_font_montserrat_14, C_TEXT);
    lv_obj_set_style_text_letter_space(w.rad_ptt_lbl, 1, 0);
    lv_obj_set_style_text_color(w.rad_ptt_lbl, lv_color_hex(0x5B6375), LV_STATE_DISABLED);
    lv_obj_align(w.rad_ptt_lbl, LV_ALIGN_TOP_MID, 0, 37);
    w.rad_ptt_sub = mk_label(w.rad_ptt, "", &lv_font_montserrat_12, C_MUTED);
    lv_obj_align(w.rad_ptt_sub, LV_ALIGN_TOP_MID, 0, 54);

    // ---- 5a2. FT8/FT4 running: replace the PTT block with a way back to the FT8 page
    w.rad_ft8_blk = mk_box(scr, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_height(w.rad_ft8_blk, PTT_H);
    w.rad_ft8_btn = mk_btn(w.rad_ft8_blk, "FT8 RUNNING\nTap to open", [](lv_event_t *) { show(SCR_FT8); },
                           nullptr, BTN_ACCENT, LV_PCT(100), PTT_H);
    lv_obj_set_style_text_align(lv_obj_get_child(w.rad_ft8_btn, 0), LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_add_flag(w.rad_ft8_blk, LV_OBJ_FLAG_HIDDEN);

    // ---- 5b. CW block: 2 x 3 macros on the left, vertical speed slider on the right
    const lv_coord_t SPD_W = 36;                       // speed column
    const lv_coord_t MAC_W = (164 - SPD_W - 6 - 6) / 2; // two macro columns (page is 164 wide here)
    const lv_coord_t MAC_H = 28;
    w.rad_cw_blk = mk_box(scr, LV_FLEX_FLOW_ROW);
    lv_obj_set_height(w.rad_cw_blk, BLK_H);
    lv_obj_set_flex_align(w.rad_cw_blk, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_t *mg = mk_box(w.rad_cw_blk, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_width(mg, MAC_W * 2 + 6);
    lv_obj_set_flex_align(mg, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(mg, 6, 0);
    for (int i = 0; i < CW_MACROS; i++) {
        const char *t = store_radio().macro[i];
        char fallback[8];
        snprintf(fallback, sizeof(fallback), "M%d", i + 1);
        lv_obj_t *b = mk_btn(mg, nullptr, radio_macro_cb, (void *)(intptr_t)i, BTN_NORMAL, MAC_W, MAC_H);
        lv_obj_set_style_radius(b, 8, 0);
        lv_obj_t *l = mk_label(b, t[0] ? t : fallback, &lv_font_montserrat_12, t[0] ? C_TEXT : C_MUTED);
        lv_obj_set_size(l, MAC_W - 4, 16);
        lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_center(l);
        lv_obj_set_style_text_color(l, lv_color_hex(0x5B6375), LV_STATE_DISABLED);
        lv_obj_set_style_bg_color(b, C_SURF, LV_STATE_DISABLED);
        lv_obj_set_style_bg_color(b, lv_color_hex(0x3A1518), LV_STATE_CHECKED);
        lv_obj_set_style_border_color(b, C_DANGER, LV_STATE_CHECKED);
        if (!t[0]) lv_obj_add_state(b, LV_STATE_DISABLED);
        w.rad_macro[i] = b;
    }
    // speed: value on top, roller trigger below, "wpm" under it; the roller opens to the left
    lv_obj_t *sc = mk_box(w.rad_cw_blk, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_size(sc, SPD_W, BLK_H);
    lv_obj_set_flex_align(sc, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(sc, 4, 0);
    w.rad_speed_lbl = mk_label(sc, "--", &lv_font_montserrat_14, C_TEXT);
    lv_obj_set_style_text_align(w.rad_speed_lbl, LV_TEXT_ALIGN_CENTER, 0);
    w.rad_speed = mk_roller_pill(sc, s_k4.speed ? s_k4.speed : 20, 8, 60, 1, "", " wpm", false, 1, true,
                                 SPD_W, 40);
    roller_on_change(w.rad_speed, [](int v) {
        s_k4.speed = v;
        k4::set_speed(v);
        char b[8];
        snprintf(b, sizeof(b), "%d", v);
        set_text(w.rad_speed_lbl, b);
    });
    mk_label(sc, "wpm", &lv_font_montserrat_12, C_MUTED);
    lv_obj_add_flag(w.rad_cw_blk, LV_OBJ_FLAG_HIDDEN);

    // ---- 5c. Panadapter (its own line)
    w.rad_pan = mk_btn(scr, LV_SYMBOL_IMAGE "  Panadapter", [](lv_event_t *) { show(SCR_SPECTRUM); }, nullptr,
                       BTN_NORMAL, LV_PCT(100), 34);

    // ---- 5d. Main  Sub  RIT/SPLT (RIT on -> split -> swap -> off)
    const lv_coord_t b3 = (CW - 12) / 3;
    lv_obj_t *vr = mk_row(scr, LV_FLEX_ALIGN_SPACE_BETWEEN);
    w.rad_m = mk_seg(vr, "Main", [](lv_event_t *) { radio_select_vfo(0); }, b3, 34);
    w.rad_s = mk_seg(vr, "Sub", [](lv_event_t *) { radio_select_vfo(1); }, b3, 34);
    w.rad_rit = mk_seg(vr, "RIT", [](lv_event_t *) { radio_rit_press(); }, b3, 34);

    // ---- 6. frequency: tap the 1 kHz / 100 Hz / 10 Hz digit to set the radio's tuning step
    w.rad_card = mk_card(scr);
    lv_obj_set_style_pad_ver(w.rad_card, 6, 0);
    lv_obj_set_style_pad_row(w.rad_card, 0, 0);
    lv_obj_set_flex_align(w.rad_card, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_t *fr = mk_box(w.rad_card, LV_FLEX_FLOW_ROW);
    lv_obj_set_width(fr, LV_SIZE_CONTENT);
    lv_obj_set_flex_align(fr, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
    for (int i = 0; i < 10; i++) {
        bool dot = (i == 2 || i == 6);
        w.rad_digit[i] = mk_label(fr, dot ? "." : "-", &lv_font_montserrat_24, dot ? C_MUTED : C_TEXT);
        if (i == 5 || i == 7 || i == 8) {
            lv_obj_add_flag(w.rad_digit[i], LV_OBJ_FLAG_CLICKABLE);
            lv_obj_set_ext_click_area(w.rad_digit[i], 6);
            lv_obj_add_event_cb(w.rad_digit[i], radio_digit_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        }
    }
    lv_obj_t *sub = mk_row(w.rad_card, LV_FLEX_ALIGN_SPACE_BETWEEN);
    w.rad_rit_lbl = mk_label(sub, "", &lv_font_montserrat_12, C_MUTED);
    w.rad_mode = mk_label(sub, "", &lv_font_montserrat_12, C_ACCENT2);
    w.rad_tx_lbl = mk_label(sub, "", &lv_font_montserrat_12, C_DANGER);
    w.rad_split_lbl = mk_label(w.rad_card, "", &lv_font_montserrat_12, C_DANGER);
    lv_obj_set_width(w.rad_split_lbl, LV_PCT(100));
    lv_obj_set_style_text_align(w.rad_split_lbl, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_add_flag(w.rad_split_lbl, LV_OBJ_FLAG_HIDDEN);

    // ---- 6b. Meters, side by side, each 45% of the width: power (S-meter on receive) and SWR.
    // Colours are fixed along each scale (green -> yellow -> red, like a real meter); a dark
    // cover from the reading to the right end hides the unlit part.
    {
        // fixed height (the receive meter's) so the page doesn't shift between receive and transmit
        lv_obj_t *mwrap = mk_box(scr, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_height(mwrap, SM_H);
        lv_obj_set_flex_align(mwrap, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_t *mr2 = mk_row(mwrap, LV_FLEX_ALIGN_SPACE_EVENLY);
        lv_obj_set_height(mr2, 22);
        w.rad_tx_meters = mr2;
        lv_obj_t *mr1 = lv_obj_create(mwrap); // receive: calibrated S-meter, absolute layout
        lv_obj_remove_style_all(mr1);
        lv_obj_set_size(mr1, METER_FULL, SM_H);
        lv_obj_clear_flag(mr1, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_clear_flag(mr1, LV_OBJ_FLAG_CLICKABLE);
        w.rad_rx_meter = mr1;
        auto meter = [&](lv_obj_t *row, lv_coord_t mw, lv_obj_t **cover, lv_obj_t **cap, const char *text) {
            const lv_coord_t METER_W = mw;
            lv_obj_t *col = mk_box(row, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_size(col, METER_W, 22);
            lv_obj_set_flex_align(col, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
            lv_obj_set_style_pad_row(col, 2, 0);
            lv_obj_t *bar = lv_obj_create(col);
            lv_obj_remove_style_all(bar);
            lv_obj_set_size(bar, METER_W, METER_H);
            lv_obj_set_style_radius(bar, 2, 0);
            lv_obj_set_style_clip_corner(bar, true, 0);
            lv_obj_clear_flag(bar, LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_clear_flag(bar, LV_OBJ_FLAG_CLICKABLE);
            auto strip = [&](lv_coord_t x, lv_coord_t wd, uint32_t c0, uint32_t c1) {
                lv_obj_t *s = lv_obj_create(bar);
                lv_obj_remove_style_all(s);
                lv_obj_set_pos(s, x, 0);
                lv_obj_set_size(s, wd, METER_H);
                lv_obj_set_style_bg_opa(s, LV_OPA_COVER, 0);
                lv_obj_set_style_bg_color(s, lv_color_hex(c0), 0);
                lv_obj_set_style_bg_grad_color(s, lv_color_hex(c1), 0);
                lv_obj_set_style_bg_grad_dir(s, LV_GRAD_DIR_HOR, 0);
            };
            strip(0, METER_W / 2, 0x22C55E, 0xEAB308);              // green -> yellow
            strip(METER_W / 2, METER_W - METER_W / 2, 0xEAB308, 0xEF4444); // yellow -> red
            *cover = lv_obj_create(bar);
            lv_obj_remove_style_all(*cover);
            lv_obj_set_pos(*cover, 0, 0);
            lv_obj_set_size(*cover, METER_W, METER_H);
            lv_obj_set_style_bg_opa(*cover, LV_OPA_COVER, 0);
            lv_obj_set_style_bg_color(*cover, lv_color_hex(0x1A1F2A), 0);
            *cap = mk_label(col, text, &lv_font_montserrat_12, C_MUTED);
            return bar;
        };
        w.rad_smeter = meter(mr2, METER_W, &w.rad_sm_cover, &w.rad_pwr_cap, "Power");
        meter(mr2, METER_W, &w.rad_swr_cover, &w.rad_swr_cap, "SWR");
        // Receive S-meter, laid out like Win4IcomSuite's: S1..S9 over the green part, +20/+40/+60
        // over the red part, a tick at every S unit and every 10 dB, then the bar and the reading.
        {
            const lv_coord_t W = METER_FULL, S9X = (lv_coord_t)(SM_S9 * W + 0.5f);
            const lv_coord_t TICK_Y = 21, LINE_Y = 21, BAR_Y = 26, BAR_H = 9, CAP_Y = 38;
            auto rect = [&](lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t wd, lv_coord_t h, uint32_t c0,
                            uint32_t c1) {
                lv_obj_t *r = lv_obj_create(parent);
                lv_obj_remove_style_all(r);
                lv_obj_set_pos(r, x, y);
                lv_obj_set_size(r, wd, h);
                lv_obj_set_style_bg_opa(r, LV_OPA_COVER, 0);
                lv_obj_set_style_bg_color(r, lv_color_hex(c0), 0);
                if (c1 != c0) {
                    lv_obj_set_style_bg_grad_color(r, lv_color_hex(c1), 0);
                    lv_obj_set_style_bg_grad_dir(r, LV_GRAD_DIR_HOR, 0);
                }
                lv_obj_clear_flag(r, LV_OBJ_FLAG_CLICKABLE);
                return r;
            };
            auto xpos = [&](bool db, int v) -> lv_coord_t { // v = S units, or dB over S9
                float f = db ? SM_S9 + v / 60.0f * (1 - SM_S9) : v / 9.0f * SM_S9;
                return (lv_coord_t)(f * W + 0.5f);
            };
            auto tick = [&](lv_coord_t x, bool major, uint32_t c) {
                lv_coord_t h = major ? 6 : 3, tx = x - 1;
                if (tx < 0) tx = 0;
                if (tx > W - 2) tx = W - 2;
                rect(mr1, tx, TICK_Y - h, 2, h, c, c);
            };
            auto label = [&](lv_coord_t x, const char *t, uint32_t c, lv_coord_t lw) {
                lv_obj_t *l = mk_label(mr1, t, &lv_font_montserrat_12, lv_color_hex(c));
                lv_obj_set_width(l, lw);
                lv_coord_t lx = x - lw / 2;
                lv_text_align_t al = LV_TEXT_ALIGN_CENTER;
                if (lx < 0) lx = 0;
                if (lx > W - lw) { lx = W - lw; al = LV_TEXT_ALIGN_RIGHT; }
                lv_obj_set_style_text_align(l, al, 0);
                lv_obj_set_pos(l, lx, 0);
            };
            const uint32_t GREEN = 0x22C55E, RED = 0xEF4444, S_TXT = 0xE5E7EB, DB_TXT = 0xF87171;
            for (int s = 1; s <= 9; s++) {
                tick(xpos(false, s), s & 1, GREEN);
                if (s & 1) {
                    char b[4];
                    snprintf(b, sizeof(b), "%d", s);
                    label(xpos(false, s), b, S_TXT, 14);
                }
            }
            for (int d = 10; d <= 60; d += 10) {
                tick(xpos(true, d), d % 20 == 0, RED);
                // +60 is at the right edge, where a centered label overlaps +40.
                if (d % 20 == 0 && d < 60) {
                    char b[6];
                    snprintf(b, sizeof(b), "+%d", d);
                    label(xpos(true, d), b, DB_TXT, 24);
                }
            }
            rect(mr1, 0, LINE_Y, S9X, 2, GREEN, GREEN); // the scale line: green to S9, red above
            rect(mr1, S9X, LINE_Y, W - S9X, 2, RED, RED);
            lv_obj_t *bar = lv_obj_create(mr1);
            lv_obj_remove_style_all(bar);
            lv_obj_set_pos(bar, 0, BAR_Y);
            lv_obj_set_size(bar, W, BAR_H);
            lv_obj_set_style_radius(bar, 2, 0);
            lv_obj_set_style_clip_corner(bar, true, 0);
            lv_obj_clear_flag(bar, LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_clear_flag(bar, LV_OBJ_FLAG_CLICKABLE);
            rect(bar, 0, 0, S9X, BAR_H, GREEN, 0xA3E635);      // green up to S9
            rect(bar, S9X, 0, W - S9X, BAR_H, 0xEAB308, RED); // yellow -> red above S9
            w.rad_rx_cover = rect(bar, 0, 0, W, BAR_H, 0x1A1F2A, 0x1A1F2A);
            lv_obj_t *cap = mk_label(mr1, "S-Meter", &lv_font_montserrat_12, C_MUTED);
            lv_obj_set_pos(cap, 0, CAP_Y);
            w.rad_sm_read = mk_label(mr1, "", &lv_font_montserrat_12, C_TEXT);
            lv_obj_set_width(w.rad_sm_read, 60);
            lv_obj_set_style_text_align(w.rad_sm_read, LV_TEXT_ALIGN_RIGHT, 0);
            lv_obj_set_pos(w.rad_sm_read, W - 60, CAP_Y);
        }
        lv_obj_add_flag(mr2, LV_OBJ_FLAG_HIDDEN); // receive first
    }

    // ---- 7. tuning dial
    w.rad_dial = lv_obj_create(scr);
    lv_obj_remove_style_all(w.rad_dial);
    lv_obj_set_size(w.rad_dial, DIAL_SZ, DIAL_SZ);
    lv_obj_set_style_radius(w.rad_dial, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(w.rad_dial, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(w.rad_dial, lv_color_hex(0x232838), 0);
    lv_obj_set_style_bg_grad_color(w.rad_dial, lv_color_hex(0x10131B), 0);
    lv_obj_set_style_bg_grad_dir(w.rad_dial, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_border_width(w.rad_dial, 2, 0);
    lv_obj_set_style_border_color(w.rad_dial, C_BORDER, 0);
    lv_obj_set_style_border_color(w.rad_dial, C_ACCENT, LV_STATE_PRESSED);
    lv_obj_set_style_shadow_color(w.rad_dial, C_ACCENT, 0);
    lv_obj_set_style_shadow_width(w.rad_dial, 0, 0);
    lv_obj_set_style_shadow_width(w.rad_dial, 16, LV_STATE_PRESSED);
    lv_obj_set_style_shadow_opa(w.rad_dial, LV_OPA_40, LV_STATE_PRESSED);
    lv_obj_add_flag(w.rad_dial, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(w.rad_dial, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(w.rad_dial, LV_OBJ_FLAG_SCROLL_CHAIN);
    lv_obj_clear_flag(w.rad_dial, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(w.rad_dial, dial_event_cb, LV_EVENT_PRESSED, nullptr);
    lv_obj_add_event_cb(w.rad_dial, dial_event_cb, LV_EVENT_PRESSING, nullptr);
    lv_obj_t *hub = lv_obj_create(w.rad_dial);
    lv_obj_remove_style_all(hub);
    lv_obj_set_size(hub, DIAL_SZ * 46 / 100, DIAL_SZ * 46 / 100);
    lv_obj_center(hub);
    lv_obj_set_style_radius(hub, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(hub, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(hub, lv_color_hex(0x161A24), 0);
    lv_obj_set_style_border_width(hub, 1, 0);
    lv_obj_set_style_border_color(hub, C_BORDER, 0);
    lv_obj_clear_flag(hub, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *tl = mk_label(hub, "TUNE", &lv_font_montserrat_12, C_MUTED);
    lv_obj_align(tl, LV_ALIGN_CENTER, 0, -8);
    w.rad_dial_step = mk_label(hub, "", &lv_font_montserrat_12, C_ACCENT);
    lv_obj_align(w.rad_dial_step, LV_ALIGN_CENTER, 0, 9);
    w.rad_dial_dot = lv_obj_create(w.rad_dial);
    lv_obj_remove_style_all(w.rad_dial_dot);
    lv_obj_set_size(w.rad_dial_dot, 14, 14);
    lv_obj_set_style_radius(w.rad_dial_dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(w.rad_dial_dot, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(w.rad_dial_dot, C_ACCENT, 0);
    lv_obj_clear_flag(w.rad_dial_dot, LV_OBJ_FLAG_CLICKABLE);
    dial_place_dot();

    // ---- 8. status + navigation
    // Every item has an explicit width (164 px row): status 62 | Bye 52 | settings 44.
    // (Mumble Audio is selected in Settings; hold it there for the Mumble session list.)
    lv_obj_t *nav = mk_row(scr, LV_FLEX_ALIGN_SPACE_BETWEEN);
    lv_obj_set_height(nav, 40);
    lv_obj_t *st = mk_row(nav, LV_FLEX_ALIGN_START);
    lv_obj_set_width(st, 62);
    lv_obj_add_flag(st, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(st, [](lv_event_t *) { k4::retry(); }, LV_EVENT_CLICKED, nullptr); // tap = retry
    w.rad_dot = lv_obj_create(st);
    lv_obj_remove_style_all(w.rad_dot);
    lv_obj_set_size(w.rad_dot, 8, 8);
    lv_obj_set_style_radius(w.rad_dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(w.rad_dot, LV_OPA_COVER, 0);
    w.rad_status = mk_label(st, "", &lv_font_montserrat_12, C_MUTED);
    lv_obj_set_style_pad_left(w.rad_status, 5, 0);
    lv_obj_set_flex_grow(w.rad_status, 1);
    lv_label_set_long_mode(w.rad_status, LV_LABEL_LONG_DOT);
    // Bye: drop the K4 link and go back to the startup page
    lv_obj_t *bye = mk_btn(
        nav, "Bye",
        [](lv_event_t *) {
            k4::disconnect();
            station_mumble_disconnect();
            s_connect_watch = 0;
            audio_morse("<AR>");
            rsp::forget_radio();
            show(SCR_STARTUP);
        },
        nullptr, BTN_NORMAL, 52, 38);
    lv_obj_set_style_text_font(bye, &lv_font_montserrat_14, 0);
    lv_obj_t *cfg = mk_btn(
        nav, LV_SYMBOL_SETTINGS,
        [](lv_event_t *) {
            s_settings_return = SCR_RADIO;
            show(SCR_SETTINGS);
        },
        nullptr, BTN_NORMAL, 44, 38);
    lv_obj_set_style_text_font(cfg, &lv_font_montserrat_16, 0);
    go(scr);
}

static void set_checked(lv_obj_t *o, bool on)
{
    if (!o) return;
    if (on) lv_obj_add_state(o, LV_STATE_CHECKED);
    else lv_obj_clear_state(o, LV_STATE_CHECKED);
}

static void set_disabled(lv_obj_t *o, bool off)
{
    if (!o) return;
    if (off) lv_obj_add_state(o, LV_STATE_DISABLED);
    else lv_obj_clear_state(o, LV_STATE_DISABLED);
}

static void add_off_style(lv_obj_t *b, lv_obj_t *lbl)
{
    if (b) lv_obj_add_style(b, &st_btn_off, LV_STATE_DISABLED);
    if (lbl) lv_obj_add_style(lbl, &st_lbl_off, LV_STATE_DISABLED);
}

static void set_off(lv_obj_t *b, lv_obj_t *lbl, bool off)
{
    set_disabled(b, off);
    set_disabled(lbl, off);
}

static void set_hidden(lv_obj_t *o, bool hide)
{
    if (!o) return;
    if (hide == lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return;
    if (hide) lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN);
}

static void radio_update()
{
    // Keep local values for anything the user is actively moving.
    k4::State st;
    snap_k4(st);
    if (s_rit_cmd_ms && s_rit_cmd_rx == s_rx && st.status == k4::Status::ONLINE &&
        lv_tick_get() - s_rit_cmd_ms < 1500) {
        if (st.rit_hz[s_rx] == s_rit_cmd_hz && st.rit_on[s_rx] == s_rit_cmd_on) {
            s_rit_cmd_ms = 0;
        } else {
            st.rit_hz[s_rx] = s_rit_cmd_hz;
            st.rit_on[s_rx] = s_rit_cmd_on;
        }
    } else if (s_rit_cmd_rx == s_rx) {
        s_rit_cmd_ms = 0;
    }
    bool dragging_speed = w.rad_speed && roller_is_open(w.rad_speed);
    int keep_speed = s_k4.speed;
    s_k4 = st;
    if (dragging_speed) s_k4.speed = keep_speed;
    bool online = st.status == k4::Status::ONLINE;

    // status line
    char b[96];
    lv_color_t dc = C_WARN;
    switch (st.status) {
    case k4::Status::ONLINE: {
        // relay: the station's radio model ("IC-7610"), direct: K4
        std::string nm = radio_short(st);
        (void)nm;
        // the bottom-left line: how the stick reaches the radio (a direct K4 is "Direct")
        const char *via = st.relay && !st.direct ? "Relay" : "Direct";
        snprintf(b, sizeof(b), "%s", st.tx ? "TX" : st.split ? "Split" : via);
        dc = st.tx ? C_DANGER : C_OK;
        break;
    }
    case k4::Status::NO_CONFIG:
        snprintf(b, sizeof(b), "Not set up");
        dc = C_MUTED;
        break;
    case k4::Status::CONNECTING: snprintf(b, sizeof(b), "Connecting"); break;
    case k4::Status::WAITING: snprintf(b, sizeof(b), "%s", st.error.empty() ? "Logging in" : st.error.c_str()); break;
    case k4::Status::FAILED:
        snprintf(b, sizeof(b), "%s", st.error.c_str());
        dc = C_DANGER;
        break;
    default: snprintf(b, sizeof(b), "%s", st.error.empty() ? "Idle" : st.error.c_str()); break;
    }
    set_text(w.rad_status, b);
    lv_obj_set_style_bg_color(w.rad_dot, dc, 0);

    // Main / Sub / RIT
    vfo_track_session();
    if (st.relay && online && st.sel >= 0) s_vfo_sel = st.sel; // the station knows the selection
    if (online && !s_rit_synced) { // first state of a session: follow the radio's RIT/split
        s_rit_synced = true;
        s_rit_state = st.split ? RIT_SPLIT : st.rit_on[s_rx] ? RIT_ON : RIT_OFF;
    }
    // the radio's own names: Main/Sub (two receivers) or VFO A/VFO B (IC-7300, TS-590)
    for (int i = 0; i < 2; i++) {
        lv_obj_t *l = lv_obj_get_child(i ? w.rad_s : w.rad_m, 0);
        const char *t = st.relay ? st.slot_lbl[i] : (i ? "Sub" : "Main");
        set_text(l, t);
        // 48 px buttons: "VFO A" needs the small font
        const lv_font_t *f = strlen(t) > 4 ? &lv_font_montserrat_12 : &lv_font_montserrat_14;
        if (lv_obj_get_style_text_font(l, 0) != f) lv_obj_set_style_text_font(l, f, 0);
    }
    // keyer range of the radio (IC-7300 6..48, TS-590 4..60, K4 8..50)
    {
        int lo = st.relay ? st.cw_min : 8, hi = st.relay ? st.cw_max : 60;
        roller_set_range(w.rad_speed, lo, hi);
    }
    // no Panadapter line for a radio without a scope (TS-590); kept when a setting turns it off
    set_hidden(w.rad_pan, online && st.relay && !st.has_scope && !st.scope_note);
    bool split_ui = rit_in_split();
    bool ft8 = online && st.op_mode != 0;
    set_checked(w.rad_m, s_vfo_sel == 0);
    set_checked(w.rad_s, s_vfo_sel == 1);
    set_disabled(w.rad_m, !online || split_ui);
    set_disabled(w.rad_s, !online || split_ui);
    set_disabled(w.rad_rit, !online || ft8);
    if (w.rad_rit) {
        lv_obj_t *rl = lv_obj_get_child(w.rad_rit, 0);
        if (rl) set_text(rl, split_ui ? "SPLT" : "RIT");
        set_checked(w.rad_rit, online && s_rit_state != RIT_OFF);
    }

    // SSB / CW and the block below them: the receive mode names the button, but the
    // transmit VFO's mode chooses PTT or the CW macros (split can have two modes).
    int txrx = st.split ? 1 : 0;
    bool cw = online && k4::is_cw(st.mode[txrx]);
    set_disabled(w.rad_mode_btn, !online);
    if ((int32_t)(lv_tick_get() - s_mode_hold_until) >= 0)
        set_text(w.rad_mode_lbl, online && mode_text(st, s_rx)[0] ? mode_text(st, s_rx) : "Mode");
    set_hidden(w.rad_cw_blk, !cw || ft8);
    if (!cw || ft8) roller_close_btn(w.rad_speed);
    set_hidden(w.rad_ssb_blk, cw || ft8);
    set_hidden(w.rad_ft8_blk, !ft8);

    // frequency digits
    char f[12];
    if (online && st.have_freq[s_rx]) {
        uint64_t hz = st.freq[s_rx];
        snprintf(f, sizeof(f), "%2u.%03u.%03u", (unsigned)(hz / 1000000ULL), (unsigned)((hz / 1000) % 1000),
                 (unsigned)(hz % 1000));
    } else {
        strcpy(f, "--.---.---");
    }
    int sd = kStepDigit[st.have_step[s_rx] ? st.step[s_rx] : 2];
    for (int i = 0; i < 10; i++) {
        char c[2] = {f[i], 0};
        set_text(w.rad_digit[i], c);
        if (i == 2 || i == 6) continue;
        bool cur = online && i == sd;
        lv_obj_set_style_text_decor(w.rad_digit[i], cur ? LV_TEXT_DECOR_UNDERLINE : LV_TEXT_DECOR_NONE, 0);
        lv_obj_set_style_text_color(w.rad_digit[i], cur ? C_ACCENT2 : (i == 9 ? C_MUTED : C_TEXT), 0);
    }
    if (online && !split_ui && st.rit_on[s_rx]) {
        snprintf(b, sizeof(b), "RIT %c%d.%03d", st.rit_hz[s_rx] < 0 ? '-' : '+', abs(st.rit_hz[s_rx]) / 1000,
                 abs(st.rit_hz[s_rx]) % 1000);
        set_text(w.rad_rit_lbl, b);
    } else {
        set_text(w.rad_rit_lbl, online ? (st.relay ? st.slot_lbl[s_vfo_sel ? 1 : 0] : (s_vfo_sel ? "Sub" : "Main")) : "");
    }
    bool split_tx = online && split_ui && st.split && st.have_freq[1];
    if (split_tx) {
        uint64_t txf = st.freq[1];
        snprintf(b, sizeof(b), "SPLIT TX %2u.%03u.%03u", (unsigned)(txf / 1000000ULL), (unsigned)((txf / 1000) % 1000),
                 (unsigned)(txf % 1000));
        set_text(w.rad_split_lbl, b);
    }
    set_hidden(w.rad_split_lbl, !split_tx);
    set_text(w.rad_mode, online ? mode_text(st, s_rx) : "");
    set_text(w.rad_tx_lbl, st.tx ? "TX" : "");
    lv_obj_set_style_border_color(w.rad_card, st.tx ? C_DANGER : C_BORDER, 0);
    uint32_t shz = k4::step_hz(st.have_step[s_rx] ? st.step[s_rx] : 2);
    if (shz >= 1000) snprintf(b, sizeof(b), "%lu kHz", (unsigned long)(shz / 1000));
    else snprintf(b, sizeof(b), "%lu Hz", (unsigned long)shz);
    if (!online) set_text(w.rad_dial_step, "");
    else if (split_ui) set_text(w.rad_dial_step, "SPLIT");
    else if (st.rit_on[s_rx]) set_text(w.rad_dial_step, "RIT");
    else set_text(w.rad_dial_step, b);

    // push-to-talk follows the selected audio path:
    //   K4 audio     -> mic streamed straight to the K4 (needs the K4 online)
    //   Mumble audio -> voice over Mumble (needs a Mumble server, not muted)
    bool mumble_path = !store_radio_audio();
    bool m_conn = s_snap.conn == AppConn::CONNECTED;
    bool no_audio = !mumble_path && online && st.relay && !st.has_audio; // station runs without audio
    bool ptt_ok = mumble_path ? (m_conn && !s_snap.self_mute) : online && !no_audio && !ft8;
    bool tx_now = mumble_path ? s_snap.tx : (k4::tx_audio_active() || st.tx);
    set_disabled(w.rad_ptt, !ptt_ok);
    // Latch mode must not re-key by itself when the path becomes valid again later.
    if (!ptt_ok && s_ui_ptt) s_ui_ptt = false;
    lv_obj_set_style_border_color(w.rad_ptt, tx_now ? C_DANGER : C_ACCENT, 0);
    lv_obj_set_style_bg_color(w.rad_ptt, tx_now ? lv_color_hex(0x3A1518) : lv_color_hex(0x1E1A3A), 0);
    lv_obj_set_style_bg_grad_color(w.rad_ptt, tx_now ? lv_color_hex(0x220C0E) : lv_color_hex(0x15132A), 0);
    // icon: microphone for Opus (direct to the station), the Mumble headset for Mumble
    static int s_ptt_icon = -1;
    if (s_ptt_icon != (int)mumble_path) {
        s_ptt_icon = mumble_path;
        lv_img_set_src(w.rad_ptt_icon, mumble_path ? &img_k4audio : &img_mic);
        lv_img_set_zoom(w.rad_ptt_icon, mumble_path ? 256 * 30 / 46 : 256); // 46 px headset drawn at 30
        lv_obj_align(w.rad_ptt_icon, LV_ALIGN_TOP_MID, 0, mumble_path ? 5 - 8 : 5);
    }
    const char *pl, *ps;
    const char *hint = store_settings().latch_ptt ? "tap to toggle" : "hold  -  or BOOT key";
    bool m_busy = s_snap.conn == AppConn::CONNECTING || s_snap.conn == AppConn::AUTHENTICATING ||
                  s_snap.conn == AppConn::WAIT_WIFI;
    if (tx_now) {
        pl = "TRANSMITTING";
        ps = mumble_path ? "via Mumble" : "direct to the radio";
    } else if (mumble_path && m_busy) {
        pl = "MUMBLE";
        ps = "connecting to the server";
    } else if (mumble_path && !m_conn) {
        pl = "MUMBLE OFFLINE";
        ps = store_station().mumble.host[0] ? "retry Mumble in Settings" : "pick Mumble in Settings";
    } else if (mumble_path && s_snap.self_mute) {
        pl = "MUTED";
        ps = "unmute on the Mumble page";
    } else if (!mumble_path && !online) {
        pl = "PUSH TO TALK";
        ps = "connect the radio";
    } else if (no_audio) {
        pl = "NO STATION AUDIO";
        ps = "Mumble Audio in Settings";
    } else {
        pl = mumble_path ? "MUMBLE PTT" : "PUSH TO TALK";
        ps = hint;
    }
    set_text(w.rad_ptt_lbl, pl);
    set_text(w.rad_ptt_sub, ps);

    // macros: enabled only when the transmit VFO is in CW; red while sending (tap = stop)
    bool cw_ok = cw;
    bool sending = online && (st.tx || st.cw_busy);
    for (int i = 0; i < CW_MACROS; i++) {
        bool has = store_radio().macro[i][0] != 0;
        set_disabled(w.rad_macro[i], !has || !(cw_ok || sending));
        set_checked(w.rad_macro[i], sending && has);
    }

    // CW speed (number above the roller trigger, "wpm" below it)
    set_disabled(w.rad_speed, !online);
    if (!online) roller_close_btn(w.rad_speed);
    if (!roller_is_open(w.rad_speed)) dragging_speed = false;
    if (!dragging_speed && online && st.speed) {
        if (roller_get(w.rad_speed) != st.speed) roller_sync(w.rad_speed, st.speed);
        snprintf(b, sizeof(b), "%d", st.speed);
        set_text(w.rad_speed_lbl, b);
    } else if (!online) {
        set_text(w.rad_speed_lbl, "--");
    }

    // Meter: S-meter (polled for the dial's receiver) or, while transmitting, forward power.
    // An amplifier's forward power replaces the radio's 100 W reading and sets the full scale.
    rsp::AmpState ast;
    snap_amp(ast);
    bool amp_tx = online && ast.present && ast.online && ast.fwd_w > 0.5f;
    if (!s_gallery) k4::smeter_enable(online ? s_rx : -1);
    float frac = 0, swr_frac = 0;
    bool txm = online && (st.tx || amp_tx);
    set_hidden(w.rad_tx_meters, !txm);
    set_hidden(w.rad_rx_meter, txm);
    if (amp_tx) frac = ast.fwd_w / (ast.max_w > 1.0f ? ast.max_w : 1500.0f);
    else if (online && st.tx) frac = st.fwd_w / 100.0f;                // 100 W full scale
    else if (online && st.relay && st.sm_frac >= 0) frac = st.sm_frac;     // station: S9 at SM_S9
    else if (online && st.smeter[s_rx] > 0) frac = st.smeter[s_rx] / 42.0f; // SM 0..42 assumed
    float swr_show = amp_tx && ast.swr >= 1.0f ? ast.swr : st.swr;
    if (txm && swr_show >= 1.0f) swr_frac = (swr_show - 1.0f) / 2.0f; // 1.0 .. 3.0 full scale
    if (frac > 1) frac = 1;
    if (frac < 0) frac = 0;
    if (swr_frac > 1) swr_frac = 1;
    // a little ballistics: fast attack, slower decay
    static float s_meter = 0, s_swr = 0;
    s_meter = frac > s_meter ? frac : s_meter + (frac - s_meter) * 0.35f;
    s_swr = swr_frac > s_swr ? swr_frac : s_swr + (swr_frac - s_swr) * 0.35f;
    lv_coord_t lit = (lv_coord_t)(s_meter * METER_W + 0.5f);
    lv_obj_set_x(w.rad_sm_cover, lit);
    lv_obj_set_width(w.rad_sm_cover, METER_W - lit);
    lit = (lv_coord_t)(s_swr * METER_W + 0.5f);
    lv_obj_set_x(w.rad_swr_cover, lit);
    lv_obj_set_width(w.rad_swr_cover, METER_W - lit);
    lit = (lv_coord_t)(s_meter * METER_FULL + 0.5f); // receive: the full-width S-meter
    lv_obj_set_x(w.rad_rx_cover, lit);
    lv_obj_set_width(w.rad_rx_cover, METER_FULL - lit);
    set_text(w.rad_sm_read, online && !txm && st.relay ? st.sm_text : "");
    if (amp_tx) {
        char pb[20];
        snprintf(pb, sizeof(pb), "%d W", (int)lroundf(ast.fwd_w));
        set_text(w.rad_pwr_cap, pb);
        lv_obj_set_style_text_color(w.rad_pwr_cap, C_ACCENT2, 0);
    } else {
        set_text(w.rad_pwr_cap, "Power");
        lv_obj_set_style_text_color(w.rad_pwr_cap, C_MUTED, 0);
    }
    if (txm && swr_show >= 1.0f) {
        char sb[16];
        snprintf(sb, sizeof(sb), "SWR %.1f", swr_show);
        set_text(w.rad_swr_cap, sb);
    } else {
        set_text(w.rad_swr_cap, "SWR");
    }

    // Band: from the VFO frequency (falls back to the radio's BN value)
    set_disabled(w.rad_band, !online);
    if ((int32_t)(lv_tick_get() - s_band_hold_until) >= 0) {
        int bnd = -1;
        if (online && st.have_freq[s_rx]) bnd = k4::band_of(st.freq[s_rx]);
        // just outside a known band edge: keep showing the band we asked for
        if (bnd < 0 && online && s_band_req >= 0 && s_band_req_rx == s_rx) bnd = s_band_req;
        if (bnd != s_band_shown) {
            s_band_shown = bnd;
            set_text(w.rad_band_lbl, !online ? "Band" : bnd >= 0 ? k4::kBands[bnd].name : "GEN");
        }
    }
}

// ---------------------------------------------------------------- STARTUP PAGE
// Radio link announcements in Morse, from Connect until Bye:
//   CONNECTED when the radio comes up, CONNECT FAIL when an attempt fails,
//   RETRYING when the link tries again after a failure or a drop (once per outage).
static void connect_watch()
{
    static k4::Status s_prev = k4::Status::IDLE;
    static bool s_fail_said = false, s_retry_said = false;
    static bool s_switching = false; // radio switch inside a live session (hot swap): no Morse
    static uint32_t s_fail_at = 0; // pending CONNECT FAIL (after the busy tone), 0 = none
    static bool s_back_pending = false;
    if (s_back_pending && !audio_morse_playing()) {
        // like Bye, without its AR: drop the link and the station's Mumble server
        s_back_pending = false;
        s_connect_watch = 0;
        k4::disconnect();
        station_mumble_disconnect();
        s_pick_return = SCR_STARTUP;
        if (s_cur == SCR_RADIO || s_cur == SCR_SPECTRUM || s_cur == SCR_PICK) show(SCR_STARTUP);
        else if (s_settings_return == SCR_RADIO) s_settings_return = SCR_STARTUP;
    }
    k4::State st;
    snap_k4(st);
    if (st.status == k4::Status::IDLE) { // Bye, never connected, or Connect not taken up yet
        s_prev = st.status;
        s_fail_at = 0;
        s_switching = false;
        return;
    }
    static uint32_t s_pressed = 0;
    if (s_connect_watch) { // Connect pressed: a fresh round of announcements
        s_pressed = s_connect_watch;
        s_connect_watch = 0;
        s_back_pending = false;
        s_fail_said = s_retry_said = false;
        s_switching = false;
        s_fail_at = 0;
        s_prev = k4::Status::CONNECTING;
    }
    // just after Connect the state can still show the previous attempt's failure
    if (s_pressed && lv_tick_get() - s_pressed < 1500 && st.status == k4::Status::FAILED) return;
    s_pressed = 0;
    k4::Status was = s_prev;
    s_prev = st.status;
    bool trying = st.status == k4::Status::CONNECTING || st.status == k4::Status::WAITING;
    if (st.status == k4::Status::ONLINE) {
        if (was != k4::Status::ONLINE && !s_switching) audio_morse("CONNECTED");
        s_switching = false;
        s_fail_said = s_retry_said = false;
        s_fail_at = 0;
    } else if (st.status == k4::Status::FAILED || st.status == k4::Status::NO_CONFIG) {
        if (was != st.status && !s_fail_said && !s_fail_at) {
            // after the busy signal (about 4.5 s) when the station's radio is in use
            s_fail_at = (lv_tick_get() + (st.error == "Radio busy" ? 4600 : 0)) | 1;
        }
        s_switching = false;
    } else if (trying && (was == k4::Status::FAILED || was == k4::Status::ONLINE) && !s_retry_said) {
        s_retry_said = true;
        if (was == k4::Status::ONLINE) s_switching = true; // leave a radio for another: stay quiet
        if (!s_fail_at && !s_switching) audio_morse("RETRYING");
    }
    if (s_fail_at && (int32_t)(lv_tick_get() - s_fail_at) >= 0) {
        s_fail_at = 0;
        s_fail_said = true;
        audio_morse("CONNECT FAIL");
        if (trying) s_retry_said = false; // the retry already began: say it next time
        // back to the Connect page once the Morse has played (a first attempt, or the
        // reconnect after a drop: the radio page is no use without a link)
        s_back_pending = true;
    }
}

// Relay radios: the Opus / Mumble choice (Settings or the web setup page).
// On a change: restart the station stream, and join or leave the station's Mumble server.
static void audio_path_watch()
{
    if (!store_relay().use_relay) return;
    static int s_last = -1;
    int now = store_station_audio() ? 1 : 0;
    if (now == s_last) return;
    bool first = s_last < 0;
    s_last = now;
    if (first) return;
    audio_play_flush();
    rsp::audio_path_changed();
    if (now) {
        station_mumble_disconnect();
    } else {
        k4::State st;
        snap_k4(st);
        if (st.status != k4::Status::IDLE && st.status != k4::Status::NO_CONFIG) station_mumble_connect();
    }
}

// "READY" once at boot, when Wi-Fi is up and the boot-time Mumble reconnect has settled
// (so its chirp doesn't land on top), or after 12 s whatever happens.
static void boot_ready_watch()
{
    static bool s_done = false;
    if (s_done) return;
    uint32_t t = lv_tick_get();
    if (t < 2500) return;
    UiSnapshot ms;
    snap_mumble(ms, false);
    bool m_busy = ms.conn == AppConn::WAIT_WIFI || ms.conn == AppConn::CONNECTING ||
                  ms.conn == AppConn::AUTHENTICATING;
    bool wifi_ok = wifi_mgr_connected() || !store_settings().wifi_ssid[0];
    static uint32_t s_settled = 0;
    if (wifi_ok && !m_busy) {
        if (!s_settled) s_settled = t | 1;
    } else {
        s_settled = 0;
    }
    if ((s_settled && t - s_settled > 600) || t > 12000) {
        s_done = true;
        audio_morse("READY");
    }
}

static void startup_k4_cb(lv_event_t *)
{
    if (!store_station_ready() || !wifi_mgr_connected()) return;
    s_connect_watch = lv_tick_get() | 1;
    k4::retry();
    station_mumble_connect();
    // Relay: choose among the station's radios. Direct K4: no list, go straight in.
    if (rsp::active()) {
        s_pick_return = SCR_STARTUP;
        show(SCR_PICK);
    } else {
        show(SCR_RADIO);
    }
}

// ---------------------------------------------------------------- PICK A RADIO
// The station offers its configured radios after attach. Buttons here; a radio that is in
// use by a local program, unplugged or off is disabled and says "(unavailable)".
// (LVGL's bundled fonts have no italic face: the note is small and muted.)
static uint32_t s_pick_seq = 0xFFFFFFFF;
static char s_pick_name[12][32];

static void pick_radio_cb(lv_event_t *e)
{
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    if (i < 0 || i >= 12 || !s_pick_name[i][0]) return;
    s_pick_return = SCR_STARTUP;
    rsp::use_radio(s_pick_name[i]);
    show(SCR_RADIO);
}

static void pick_back_cb(lv_event_t *)
{
    if (s_pick_return != SCR_STARTUP) { // opened in a session: keep it, go back
        ScreenId back = s_pick_return;
        s_pick_return = SCR_STARTUP;
        show(back);
        return;
    }
    rsp::forget_radio();
    k4::disconnect();
    station_mumble_disconnect();
    show(SCR_STARTUP);
}

static void pick_rebuild()
{
    lv_obj_clean(w.pick_list);
    rsp::RadioList rl;
    snap_radios(rl);
    memset(s_pick_name, 0, sizeof(s_pick_name));
    for (int i = 0; i < rl.n && i < 12; i++) {
        const rsp::RadioInfo &r = rl.radios[i];
        strlcpy(s_pick_name[i], r.name, sizeof(s_pick_name[i]));
        lv_obj_t *row = lv_obj_create(w.pick_list);
        lv_obj_remove_style_all(row);
        lv_obj_set_size(row, LV_PCT(100), 72);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_row(row, 2, 0);
        lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_t *b = mk_btn(row, nullptr, pick_radio_cb, (void *)(intptr_t)i, BTN_NORMAL, LV_PCT(100), 38);
        lv_obj_t *l = mk_label(b, r.name, &lv_font_montserrat_14, C_TEXT);
        lv_obj_center(l);
        if (rl.active[0] && !strcmp(rl.active, r.name)) lv_obj_set_style_border_color(b, C_ACCENT, 0);
        const char *sub;
        char buf[96];
        if (!r.available) {
            // disabled button; the reason is under it
            lv_obj_add_state(b, LV_STATE_DISABLED);
            snprintf(buf, sizeof(buf), "Unavailable: %s", r.detail[0] ? r.detail : "radio is off or unplugged");
            sub = buf;
        } else {
            snprintf(buf, sizeof(buf), "%s%s%s", r.model, r.address[0] ? "  " : "", r.address);
            sub = buf;
        }
        lv_obj_t *u = mk_label(row, sub, &lv_font_montserrat_12, C_MUTED);
        lv_obj_set_size(u, LV_PCT(100), 28);
        lv_obj_set_style_pad_left(u, 10, 0);
        lv_label_set_long_mode(u, LV_LABEL_LONG_WRAP);
    }
}

static void pick_power_cb(lv_event_t *)
{
    s_power_from_pick = true;
    s_power_check = false;
    rsp::peripherals_get();
    show(SCR_POWER);
}

static void pick_refresh()
{
    k4::State ks;
    snap_k4(ks);
    // A picker opened by Connect goes back to the radio page once the link is up. A
    // picker opened from the radio page or Settings stays open: the old session may
    // still be online while the operator chooses another radio.
    if (ks.status == k4::Status::ONLINE && s_pick_return == SCR_STARTUP) {
        s_power_check = false;
        show(SCR_RADIO);
        return;
    }
    rsp::RadioList rl;
    snap_radios(rl);
    bool fresh = rl.seq != s_pick_seq;
    if (fresh) {
        s_pick_seq = rl.seq;
        pick_rebuild();
    }
    // Power work is finished: a fresh list with an available radio goes straight to the main
    // radio page (prefer the station's active radio, else the first one that answers).
    if (fresh && s_power_check) {
        s_power_check = false;
        int pick = -1;
        if (rl.active[0]) {
            for (int i = 0; i < rl.n; i++) {
                if (!strcmp(rl.radios[i].name, rl.active)) {
                    if (rl.radios[i].available) pick = i;
                    break;
                }
            }
        }
        if (pick < 0) {
            for (int i = 0; i < rl.n; i++) {
                if (rl.radios[i].available) {
                    pick = i;
                    break;
                }
            }
        }
        if (pick >= 0) {
            s_pick_return = SCR_STARTUP;
            rsp::use_radio(rl.radios[pick].name);
            show(SCR_RADIO);
            return;
        }
    }
    int avail = 0;
    for (int i = 0; i < rl.n; i++) {
        if (rl.radios[i].available) avail++;
    }
    bool none = rl.n == 0;
    bool none_avail = rl.received && rl.n > 0 && avail == 0;
    set_hidden(w.pick_note, !(none || none_avail));
    if (none) {
        const char *why;
        if (rl.received) why = "No radios are set up at the station";
        else if (ks.status == k4::Status::IDLE || ks.status == k4::Status::FAILED) why = "Not connected";
        else if (ks.status == k4::Status::NO_CONFIG) why = "Relay key not set";
        else why = "Looking for radios...";
        set_text(w.pick_note, why);
    } else if (none_avail) {
        set_text(w.pick_note, "No radio available");
    }
    // Power Control is offered only when the station has a working LPC9.
    rsp::PowerState ps;
    snap_power(ps);
    set_hidden(w.pick_power, !(ps.present && ps.online));
}

static void build_pick()
{
    lv_obj_t *scr = mk_screen();
    lv_obj_set_style_pad_all(scr, 10, 0);
    lv_obj_set_style_pad_row(scr, 6, 0);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *hdr = mk_row(scr, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_height(hdr, 26);
    lv_obj_set_style_pad_column(hdr, 4, 0);
    lv_obj_t *ic = lv_img_create(hdr);
    lv_img_set_src(ic, &img_appicon_small);
    mk_label(hdr, "RemoteStick", &lv_font_montserrat_16, lv_color_hex(0x38BDF8));
    lv_obj_t *ttl = mk_label(scr, "Choose a radio", &lv_font_montserrat_16, C_TEXT);
    lv_obj_set_width(ttl, LV_PCT(100));
    lv_obj_set_style_text_align(ttl, LV_TEXT_ALIGN_CENTER, 0);
    w.pick_note = mk_label(scr, "", &lv_font_montserrat_12, C_MUTED);
    lv_obj_set_width(w.pick_note, LV_PCT(100));
    lv_obj_set_style_text_align(w.pick_note, LV_TEXT_ALIGN_CENTER, 0);
    w.pick_list = lv_obj_create(scr);
    lv_obj_remove_style_all(w.pick_list);
    lv_obj_set_width(w.pick_list, LV_PCT(100));
    lv_obj_set_flex_grow(w.pick_list, 1);
    lv_obj_set_flex_flow(w.pick_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(w.pick_list, 4, 0);
    lv_obj_set_style_pad_all(w.pick_list, 2, 0);
    lv_obj_set_scroll_dir(w.pick_list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(w.pick_list, LV_SCROLLBAR_MODE_OFF);
    w.pick_power = mk_btn(scr, LV_SYMBOL_POWER "  Power Control", pick_power_cb, nullptr, BTN_NORMAL, LV_PCT(100), 40);
    lv_obj_add_flag(w.pick_power, LV_OBJ_FLAG_HIDDEN);
    lv_obj_t *back = mk_btn(scr, LV_SYMBOL_LEFT "  Back", pick_back_cb, nullptr, BTN_NORMAL, LV_PCT(100), 40);
    (void)back;
    rsp::RadioList rl;
    snap_radios(rl);
    s_pick_seq = rl.seq;
    pick_rebuild();
    go(scr);
}

static void build_startup()
{
    lv_obj_t *scr = mk_screen();
    lv_obj_set_style_pad_ver(scr, 14, 0); // room for the setup message, even with a long IP
    lv_obj_set_style_pad_hor(scr, 4, 0); // "K4 RemoteStick" at 20 px needs 163 px
    lv_obj_set_style_pad_row(scr, 0, 0);
    lv_obj_set_flex_align(scr, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *ic = lv_img_create(scr);
    lv_img_set_src(ic, &img_appicon_big);
    mk_spacer(scr, 10);
    lv_obj_t *tt = mk_row(scr, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(tt, 4, 0);
    mk_label(tt, "RemoteStick", &lv_font_montserrat_20, lv_color_hex(0x38BDF8));
    lv_obj_t *sub = mk_label(scr, APP_TITLE_TOP, &lv_font_montserrat_12, C_MUTED);
    lv_obj_set_style_text_letter_space(sub, 2, 0);
    mk_spacer(scr, 12);

    // Wi-Fi status card (or a setup button when not connected)
    w.st_wifi_card = mk_card(scr);
    lv_obj_set_style_pad_all(w.st_wifi_card, 10, 0);
    lv_obj_t *wr = mk_row(w.st_wifi_card, LV_FLEX_ALIGN_START);
    // Wi-Fi icon, coloured by signal (startup_update)
    w.st_wifi_dot = mk_label(wr, LV_SYMBOL_WIFI, &lv_font_montserrat_16, C_MUTED);
    w.st_wifi_l1 = mk_label(wr, "", &lv_font_montserrat_14, C_TEXT);
    lv_obj_set_style_pad_left(w.st_wifi_l1, 6, 0);
    lv_obj_set_flex_grow(w.st_wifi_l1, 1);
    lv_label_set_long_mode(w.st_wifi_l1, LV_LABEL_LONG_DOT);
    w.st_wifi_l2 = mk_label(w.st_wifi_card, "", &lv_font_montserrat_12, C_MUTED);
    w.st_wifi_btn = mk_btn(
        w.st_wifi_card, LV_SYMBOL_WIFI "  Wi-Fi Setup",
        [](lv_event_t *) {
            s_wifi_return = SCR_STARTUP;
            show(SCR_WIFI);
        },
        nullptr, BTN_NORMAL, LV_PCT(100), 36);
    mk_spacer(scr, 14); // keeps the footer on the page while Wi-Fi connects

    // Not set up: where to do it
    w.st_setup_card = mk_card(scr);
    lv_obj_set_style_pad_all(w.st_setup_card, 10, 0);
    lv_obj_set_style_border_color(w.st_setup_card, C_WARN, 0);
    lv_obj_set_style_border_width(w.st_setup_card, 1, 0);
    w.st_setup_lbl = mk_label(w.st_setup_card, "", &lv_font_montserrat_14, C_TEXT);
    lv_obj_set_width(w.st_setup_lbl, LV_PCT(100));
    lv_label_set_long_mode(w.st_setup_lbl, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(w.st_setup_lbl, LV_TEXT_ALIGN_CENTER, 0);

    // Set up: the station and the Connect button
    w.st_name = mk_label(scr, "", &lv_font_montserrat_16, C_TEXT);
    lv_obj_set_width(w.st_name, LV_PCT(100));
    lv_label_set_long_mode(w.st_name, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(w.st_name, LV_TEXT_ALIGN_CENTER, 0);
    w.st_k4_ip = mk_label(scr, "", &lv_font_montserrat_12, C_MUTED);
    lv_obj_set_width(w.st_k4_ip, LV_PCT(100));
    lv_label_set_long_mode(w.st_k4_ip, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(w.st_k4_ip, LV_TEXT_ALIGN_CENTER, 0);
    mk_spacer(scr, 10);
    w.st_k4_btn = mk_btn(scr, nullptr, startup_k4_cb, nullptr, BTN_ACCENT, LV_PCT(100), 48);
    w.st_k4_lbl = mk_label(w.st_k4_btn, "Connect", &lv_font_montserrat_16, C_TEXT);
    lv_obj_center(w.st_k4_lbl);
    mk_spacer(scr, 6);
    w.st_url = mk_label(scr, "", &lv_font_montserrat_12, lv_color_hex(0x6B7489));
    lv_obj_set_width(w.st_url, LV_PCT(100));
    lv_label_set_long_mode(w.st_url, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(w.st_url, LV_TEXT_ALIGN_CENTER, 0);
    // Settings, reachable before connecting (Wi-Fi, audio, mic, display)
    mk_spacer(scr, 12);
    lv_obj_t *sb = mk_btn(
        scr, LV_SYMBOL_SETTINGS "  Settings",
        [](lv_event_t *) {
            s_settings_return = SCR_STARTUP;
            show(SCR_SETTINGS);
        },
        nullptr, BTN_NORMAL, LV_PCT(100), 48);
    lv_obj_set_style_text_font(sb, &lv_font_montserrat_16, 0);

    // footer, pushed to the bottom
    lv_obj_t *grow = lv_obj_create(scr);
    lv_obj_remove_style_all(grow);
    lv_obj_set_width(grow, 1);
    lv_obj_set_flex_grow(grow, 1);
    lv_obj_t *cp = mk_label(scr,
                            "Copyright (c) 2026 by\nGerry Hull, W1VE.\nMIT Licensed.",
                            &lv_font_montserrat_12, lv_color_hex(0x6B7489));
    lv_obj_set_width(cp, LV_PCT(100));
    lv_label_set_long_mode(cp, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(cp, LV_TEXT_ALIGN_CENTER, 0);
    // lower left: green battery icon, like a phone status icon
    mk_spacer(scr, 4);
    lv_obj_t *br = mk_row(scr, LV_FLEX_ALIGN_START);
    lv_obj_set_height(br, 20);
    lv_obj_set_style_pad_column(br, 1, 0);
    lv_obj_t *batt_shell = lv_obj_create(br);
    lv_obj_remove_style_all(batt_shell);
    lv_obj_set_size(batt_shell, 32, 20);
    lv_obj_clear_flag(batt_shell, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_opa(batt_shell, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_color(batt_shell, C_OK, 0);
    lv_obj_set_style_border_width(batt_shell, 2, 0);
    lv_obj_set_style_border_opa(batt_shell, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(batt_shell, 4, 0);
    lv_obj_set_style_pad_all(batt_shell, 0, 0);
    w.st_batt_fill = lv_obj_create(batt_shell);
    lv_obj_remove_style_all(w.st_batt_fill);
    lv_obj_clear_flag(w.st_batt_fill, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(w.st_batt_fill, C_OK, 0);
    lv_obj_set_style_bg_opa(w.st_batt_fill, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(w.st_batt_fill, 1, 0);
    lv_obj_set_pos(w.st_batt_fill, 0, 0);
    lv_obj_set_size(w.st_batt_fill, 0, 16);
    w.st_batt_bolt = mk_label(batt_shell, LV_SYMBOL_CHARGE, &lv_font_montserrat_12, C_TEXT);
    lv_obj_center(w.st_batt_bolt);
    lv_obj_t *nub = lv_obj_create(br);
    lv_obj_remove_style_all(nub);
    lv_obj_clear_flag(nub, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(nub, 3, 9);
    lv_obj_set_style_bg_color(nub, C_OK, 0);
    lv_obj_set_style_bg_opa(nub, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(nub, 1, 0);
    go(scr);
}

static void startup_update()
{
    const Settings &stt = store_settings();
    bool up = wifi_mgr_connected();
    char b[128];
    if (up) {
        snprintf(b, sizeof(b), "%s", stt.wifi_ssid);
        set_text(w.st_wifi_l1, b);
        int r = wifi_mgr_rssi();
        snprintf(b, sizeof(b), "IP %s\nSignal %d dBm", wifi_mgr_ip(), r);
        set_text(w.st_wifi_l2, b);
        lv_obj_set_style_text_color(w.st_wifi_dot, r > -60 ? C_OK : (r > -75 ? C_WARN : C_DANGER), 0);
    } else {
        set_text(w.st_wifi_l1, stt.wifi_ssid[0] ? "Wi-Fi connecting" : "Wi-Fi not set up");
        set_text(w.st_wifi_l2, stt.wifi_ssid[0] ? stt.wifi_ssid : "");
        lv_obj_set_style_text_color(w.st_wifi_dot, stt.wifi_ssid[0] ? C_WARN : C_MUTED, 0);
    }
    set_hidden(w.st_wifi_btn, up);
    set_hidden(w.st_wifi_l2, !up && !stt.wifi_ssid[0]);
    {
        const BatteryState &bs = s_gallery ? s_g_batt : battery_get();
        int pct = bs.present ? bs.percent : 0;
        int fill_w = (pct * 28 + 50) / 100;
        if (fill_w > 28) fill_w = 28;
        if (fill_w > 0 && fill_w < 2) fill_w = 2;
        set_hidden(w.st_batt_fill, fill_w <= 0);
        if (fill_w > 0 && lv_obj_get_width(w.st_batt_fill) != fill_w) lv_obj_set_width(w.st_batt_fill, fill_w);
        set_hidden(w.st_batt_bolt, bs.present && !bs.charging);
    }

    // Wi-Fi up but not set up: only the pointer to the web page. Set up: name + Connect.
    bool ready = store_station_ready();
    set_hidden(w.st_setup_card, ready);
    set_hidden(w.st_name, !ready);
    set_hidden(w.st_k4_ip, !ready);
    set_hidden(w.st_k4_btn, !ready);
    set_hidden(w.st_url, !ready || !up);
    if (!ready) {
        if (up) {
            snprintf(b, sizeof(b),
                     "Go to the RemoteStick webpage at\nhttp://%s\nwith your phone or PC, and enter the station key.",
                     wifi_mgr_ip());
        } else {
            snprintf(b, sizeof(b),
                     "Connect Wi-Fi first.\nThen open the RemoteStick webpage on your phone or PC and enter the station key.");
        }
        set_text(w.st_setup_lbl, b);
    }
    if (ready) {
        const StationCfg &sc = store_station();
        set_text(w.st_name, sc.name);
        k4::State ks;
        snap_k4(ks);
        std::string how;
        if (store_relay().use_relay) how = ks.radio.empty() ? "through the relay" : ks.radio + " through the relay";
        else how = std::string("Elecraft K4 at ") + store_radio().host;
        if (store_relay().use_relay && store_station_audio()) how += "\nAudio: from the station";
        else if (sc.mumble.host[0]) how += std::string("\nAudio: Mumble ") + sc.mumble.host;
        set_text(w.st_k4_ip, how.c_str());
        set_disabled(w.st_k4_btn, !up);
        snprintf(b, sizeof(b), "Setup: http://%s", wifi_mgr_ip());
        set_text(w.st_url, b);
    }
}

// ---------------------------------------------------------------- SPECTRUM (landscape 640 x 172)
// Canvas on the left (spectrum trace over a waterfall), control column on the right.
#define SP_W 576
#define SP_H 146
#define SP_SPEC_H ((SP_H * 3) / 4)          // trace area height: 75% spectrum, 25% waterfall
#define SP_WF_Y (SP_SPEC_H + 1)             // first waterfall row
#define SP_WF_H (SP_H - SP_WF_Y)            // waterfall rows
#define SP_TOP 24                           // top bar height

static const char *s_sp_hint = nullptr;      // transient message for the top bar
static uint32_t s_sp_hint_until = 0;
static lv_color_t *s_sp_buf = nullptr;       // canvas pixels (PSRAM)
static lv_color_t s_wf_pal[256];             // waterfall palette
static k4::PanFrame s_pf;                    // latest frame copy
static uint32_t s_pf_seq = 0;
static int s_sp_rx_shown = -1;
static int64_t s_sp_center = 0;              // centre of the last drawn row
static uint32_t s_sp_span = 0;               // span of the last drawn row
static float s_sp_floor = -1;                // smoothed noise floor (bin units)
static uint8_t s_col[SP_W];                  // per-column value of the last frame
static lv_timer_t *s_sp_timer = nullptr;
// touch
static bool s_sp_drag = false;
static lv_coord_t s_sp_x0 = 0;
static uint64_t s_sp_f0 = 0;
static float s_sp_hzpp = 0;                  // Hz per column, last frame

static const uint32_t kSpans[] = {5000, 10000, 20000, 50000, 100000, 200000, 368000};
static const int kNSpans = sizeof(kSpans) / sizeof(kSpans[0]);

static void sp_build_palette()
{
    // black -> navy -> blue -> cyan -> yellow -> red -> white
    struct Stop { int at; uint8_t r, g, b; };
    static const Stop st[] = {{0, 0, 0, 0},       {50, 10, 14, 70},  {100, 30, 60, 200}, {150, 20, 200, 220},
                              {195, 240, 220, 40}, {235, 240, 60, 30}, {255, 255, 255, 255}};
    for (int i = 0; i < 256; i++) {
        int k = 0;
        while (k < 5 && i > st[k + 1].at) k++;
        const Stop &a = st[k], &b = st[k + 1];
        int span = b.at - a.at;
        int t = span ? (i - a.at) * 256 / span : 0;
        s_wf_pal[i] = lv_color_make(a.r + ((b.r - a.r) * t >> 8), a.g + ((b.g - a.g) * t >> 8), a.b + ((b.b - a.b) * t >> 8));
    }
}

static uint32_t sp_current_span(const k4::PanFrame &pf)
{
    uint32_t tier = (uint32_t)pf.tier_khz * 1000;
    uint32_t usable = (uint32_t)(tier * 0.958f); // outermost ~2% of bins fall off
    uint32_t want = s_k4.span[s_rx] ? s_k4.span[s_rx] : usable;
    return want < usable ? want : usable;
}

static void sp_clear_waterfall()
{
    if (!s_sp_buf) return;
    lv_color_t bg = lv_color_hex(0x05070B);
    for (int i = SP_WF_Y * SP_W; i < SP_H * SP_W; i++) s_sp_buf[i] = bg;
}

static void sp_fmt_freq(char *b, size_t n, uint64_t hz, bool fine)
{
    if (fine) snprintf(b, n, "%u.%03u.%02u", (unsigned)(hz / 1000000ULL), (unsigned)((hz / 1000) % 1000), (unsigned)((hz % 1000) / 10));
    else snprintf(b, n, "%u.%03u", (unsigned)(hz / 1000000ULL), (unsigned)((hz / 1000) % 1000));
}

// Render the latest frame: trace + one new waterfall row + markers + grid labels.
static void sp_render(const k4::PanFrame &pf)
{
    if (!s_sp_buf || pf.nbins == 0) return;
    const uint32_t tier = (uint32_t)pf.tier_khz * 1000;
    const uint32_t span = sp_current_span(pf);
    const double hzpp = (double)span / SP_W;
    const double f_left = (double)pf.center_hz - span / 2.0;
    const double bin_lo = (double)pf.center_hz - tier / 2.0; // frequency at bin 0's lower edge
    const double bins_per_hz = (double)pf.nbins / tier;
    s_sp_hzpp = (float)hzpp;

    // ---- per-column value (peak of the bins under the column, interpolated when zoomed in)
    for (int x = 0; x < SP_W; x++) {
        double fa = f_left + x * hzpp, fb = fa + hzpp;
        double ia = (fa - bin_lo) * bins_per_hz, ib = (fb - bin_lo) * bins_per_hz;
        int a = (int)ia, b = (int)ib;
        if (a < 0) a = 0;
        if (b > pf.nbins - 1) b = pf.nbins - 1;
        uint8_t v = 0;
        if (b <= a) {
            double fi = (ia + ib) / 2 - 0.5;
            int i0 = (int)fi;
            if (i0 < 0) i0 = 0;
            if (i0 > pf.nbins - 2) i0 = pf.nbins - 2;
            double t = fi - i0;
            if (t < 0) t = 0;
            if (t > 1) t = 1;
            v = (uint8_t)(pf.bins[i0] * (1 - t) + pf.bins[i0 + 1] * t);
        } else {
            for (int i = a; i <= b; i++)
                if (pf.bins[i] > v) v = pf.bins[i];
        }
        s_col[x] = v;
    }

    // ---- noise floor: 20th percentile of the columns, smoothed
    uint16_t hist[256] = {0};
    for (int x = 0; x < SP_W; x++) hist[s_col[x]]++;
    int acc = 0, p20 = 0;
    for (int i = 0; i < 256; i++) {
        acc += hist[i];
        if (acc >= SP_W / 5) {
            p20 = i;
            break;
        }
    }
    if (s_sp_floor < 0) s_sp_floor = p20;
    else s_sp_floor += (p20 - s_sp_floor) * 0.15f;
    const float lo = s_sp_floor - 8, hi = s_sp_floor + 52; // trace window (dB)
    const float wlo = s_sp_floor - 3, whi = s_sp_floor + 40; // waterfall colour window

    // ---- waterfall: follow tuning by shifting history sideways, clear on span/tier change
    if (s_sp_rx_shown != s_rx || s_sp_span != span) {
        sp_clear_waterfall();
        s_sp_rx_shown = s_rx;
        s_sp_span = span;
        s_sp_center = pf.center_hz;
    }
    int dx = (int)lround((double)(pf.center_hz - s_sp_center) / hzpp);
    if (dx != 0) {
        if (dx >= SP_W || dx <= -SP_W) {
            sp_clear_waterfall();
        } else {
            lv_color_t bg = lv_color_hex(0x05070B);
            for (int y = SP_WF_Y; y < SP_H; y++) {
                lv_color_t *row = s_sp_buf + y * SP_W;
                if (dx > 0) {
                    memmove(row, row + dx, (SP_W - dx) * sizeof(lv_color_t));
                    for (int x = SP_W - dx; x < SP_W; x++) row[x] = bg;
                } else {
                    memmove(row - dx, row, (SP_W + dx) * sizeof(lv_color_t));
                    for (int x = 0; x < -dx; x++) row[x] = bg;
                }
            }
        }
        s_sp_center += (int64_t)lround(dx * hzpp);
    }
    // scroll down one row, newest row at the top
    memmove(s_sp_buf + (SP_WF_Y + 1) * SP_W, s_sp_buf + SP_WF_Y * SP_W, (SP_WF_H - 1) * SP_W * sizeof(lv_color_t));
    lv_color_t *top = s_sp_buf + SP_WF_Y * SP_W;
    for (int x = 0; x < SP_W; x++) {
        float t = (s_col[x] - wlo) / (whi - wlo);
        int ci = t <= 0 ? 0 : (t >= 1 ? 255 : (int)(t * 255));
        top[x] = s_wf_pal[ci];
    }

    // ---- markers in frequency space
    const uint64_t vfo = s_k4.freq[s_rx];
    const uint64_t other = s_k4.freq[s_rx ^ 1];
    const uint8_t md = s_k4.mode[s_rx];
    int bw = s_k4.bw[s_rx] ? s_k4.bw[s_rx] : (k4::is_cw(md) ? 400 : 2700);
    double pb_lo, pb_hi; // approximate passband
    if (md == 1) { pb_lo = (double)vfo - bw; pb_hi = (double)vfo; }                 // LSB
    else if (md == 2 || md == 6) { pb_lo = (double)vfo; pb_hi = (double)vfo + bw; }  // USB, DATA
    else { pb_lo = (double)vfo - bw / 2.0; pb_hi = (double)vfo + bw / 2.0; }         // CW, AM, FM
    auto col_of = [&](double f) { return (int)floor((f - f_left) / hzpp); };
    int pb_a = col_of(pb_lo), pb_b = col_of(pb_hi);
    int vx = vfo ? col_of((double)vfo) : -1;
    int ox = other ? col_of((double)other) : -1;

    // grid: a "nice" step giving about 5 divisions
    static const uint32_t steps[] = {500, 1000, 2000, 2500, 5000, 10000, 20000, 25000, 50000, 100000};
    uint32_t gstep = steps[0];
    for (uint32_t s : steps)
        if (span / s >= 4) gstep = s;
    bool grid_col[SP_W] = {false};
    int nlab = 0;
    uint64_t g0 = ((uint64_t)f_left / gstep + 1) * gstep;
    for (uint64_t g = g0; g < f_left + span && nlab < 8; g += gstep) {
        int gx = col_of((double)g);
        if (gx < 0 || gx >= SP_W) continue;
        grid_col[gx] = true;
        char b[16];
        sp_fmt_freq(b, sizeof(b), g, gstep < 1000);
        lv_obj_t *l = w.sp_grid_lbl[nlab++];
        set_text(l, b);
        lv_obj_clear_flag(l, LV_OBJ_FLAG_HIDDEN);
        int lx = gx - 22;
        if (lx < 0) lx = 0;
        if (lx > SP_W - 46) lx = SP_W - 46;
        lv_obj_set_pos(l, lx, 1);
    }
    for (int i = nlab; i < 8; i++) lv_obj_add_flag(w.sp_grid_lbl[i], LV_OBJ_FLAG_HIDDEN);

    // ---- trace area
    const lv_color_t c_bg = lv_color_hex(0x0A0D14), c_pb = lv_color_hex(0x1C1838), c_grid = lv_color_hex(0x1E2432);
    const lv_color_t c_fill = lv_color_hex(0x2A3F7A), c_line = lv_color_hex(0x8FB4FF);
    const lv_color_t c_vfo = lv_color_hex(0xFF5A5A), c_oth = lv_color_hex(0xF59E0B);
    auto ytop_of = [&](uint8_t v) {
        float t = (v - lo) / (hi - lo);
        int h = t <= 0 ? 0 : (t >= 1 ? SP_SPEC_H - 1 : (int)(t * (SP_SPEC_H - 1)));
        return SP_SPEC_H - 1 - h;
    };
    for (int x = 0; x < SP_W; x++) {
        bool in_pb = x >= pb_a && x <= pb_b;
        lv_color_t bgc = grid_col[x] ? c_grid : (in_pb ? c_pb : c_bg);
        int ytop = ytop_of(s_col[x]);
        // outline joins to the neighbour so steep edges stay visible
        int prev = x > 0 ? ytop_of(s_col[x - 1]) : ytop;
        int y_line_a = ytop < prev ? ytop : prev;
        for (int y = 0; y < SP_SPEC_H; y++) {
            lv_color_t c;
            if (y >= y_line_a && y <= ytop) c = c_line;
            else if (y > ytop) c = c_fill;
            else c = (y % 15 == 14) ? c_grid : bgc;
            s_sp_buf[y * SP_W + x] = c;
        }
    }
    // separator
    for (int x = 0; x < SP_W; x++) s_sp_buf[SP_SPEC_H * SP_W + x] = lv_color_hex(0x272D3A);
    // VFO markers through the trace area (waterfall keeps its history clean)
    if (ox >= 0 && ox < SP_W && ox != vx)
        for (int y = 0; y < SP_SPEC_H; y += 2) s_sp_buf[y * SP_W + ox] = c_oth;
    if (vx >= 0 && vx < SP_W)
        for (int y = 0; y < SP_SPEC_H; y++) s_sp_buf[y * SP_W + vx] = c_vfo;

    lv_obj_invalidate(w.sp_canvas);
}

static void sp_header_update()
{
    char b[48];
    bool online = s_k4.status == k4::Status::ONLINE;
    if (online && s_k4.have_freq[s_rx]) {
        uint64_t hz = s_k4.freq[s_rx];
        snprintf(b, sizeof(b), "%u.%03u.%03u", (unsigned)(hz / 1000000ULL), (unsigned)((hz / 1000) % 1000),
                 (unsigned)(hz % 1000));
    } else {
        snprintf(b, sizeof(b), "--.---.---");
    }
    set_text(w.sp_freq, b);
    lv_obj_set_style_text_color(w.sp_freq, s_k4.tx ? C_DANGER : C_TEXT, 0);
    set_text(w.sp_mode, online ? mode_text(s_k4, s_rx) : "");
    uint32_t sp = s_k4.span[s_rx];
    if (sp) snprintf(b, sizeof(b), "SPAN %lu kHz", (unsigned long)((sp + 500) / 1000));
    else b[0] = 0;
    set_text(w.sp_span, b);
    bool no_scope = online && s_k4.relay && !s_k4.has_scope;
    if (!online) {
        snprintf(b, sizeof(b), "%s %s", radio_short(s_k4).c_str(),
                 s_k4.status == k4::Status::NO_CONFIG ? "not set up" : "offline");
        set_text(w.sp_info, b);
    }
    set_hidden(w.sp_noscope, !no_scope);
    if (no_scope) {
        std::string t = s_k4.scope_note ? "Panadapter needs 115K baud setting from " + radio_short(s_k4) + " to work"
                                        : "The " + radio_short(s_k4) + " has no panadapter";
        set_text(w.sp_noscope, t.c_str());
    }
    if (!online) {
    } else if (no_scope) set_text(w.sp_info, "NO SCOPE"); // the station's radio offers none (baud rate)
    else if (s_k4.tx) set_text(w.sp_info, "TX");
    else if (s_k4.rit_on[s_rx]) {
        snprintf(b, sizeof(b), "RIT %+d", s_k4.rit_hz[s_rx]);
        set_text(w.sp_info, b);
    } else {
        uint32_t shz = k4::step_hz(s_k4.have_step[s_rx] ? s_k4.step[s_rx] : 2);
        snprintf(b, sizeof(b), "STEP %lu%s", (unsigned long)(shz >= 1000 ? shz / 1000 : shz), shz >= 1000 ? "k" : "");
        set_text(w.sp_info, b);
    }
    lv_obj_set_style_text_color(w.sp_info, s_k4.tx || !online ? C_DANGER : no_scope ? C_WARN : C_MUTED, 0);
    vfo_track_session();
    {
        // M/S, or A/B on a one-receiver radio ("VFO A" -> "A")
        const char *sl = s_k4.relay ? s_k4.slot_lbl[s_vfo_sel ? 1 : 0] : (s_vfo_sel ? "S" : "M");
        if (!strncmp(sl, "VFO ", 4)) sl += 4;
        char c[2] = {sl[0] ? sl[0] : '?', 0};
        set_text(lv_obj_get_child(w.sp_ms, 0), c);
    }

    // TX button: CW -> macro panel (stop while sending); other modes -> Mumble PTT
    bool cw = online && k4::is_cw(s_k4.mode[s_k4.split ? 1 : 0]);
    bool sending = online && (s_k4.tx || s_k4.cw_busy);
    snap_mumble(s_snap, false);
    bool mumble_path = !store_radio_audio();
    bool mumble_ok = mumble_path ? (s_snap.conn == AppConn::CONNECTED && !s_snap.self_mute)
                                 : online && (!s_k4.relay || s_k4.has_audio);
    bool ptt_tx = mumble_path ? s_snap.tx : (k4::tx_audio_active() || s_k4.tx);
    const char *tl;
    lv_color_t bc = C_ACCENT;
    if (cw) {
        tl = sending ? "STOP" : "CW";
        if (sending) bc = C_DANGER;
        set_disabled(w.sp_tx, false);
    } else {
        tl = ptt_tx ? "TX" : "PTT";
        if (ptt_tx) bc = C_DANGER;
        else if (!mumble_ok) bc = C_BORDER; // looks idle; a press explains why (see sp_tx_cb)
        set_disabled(w.sp_tx, false);
        if (!mumble_ok && s_ui_ptt && !store_settings().latch_ptt) s_ui_ptt = false;
        lv_obj_add_flag(w.sp_macros, LV_OBJ_FLAG_HIDDEN);
    }
    set_text(w.sp_tx_lbl, tl);
    lv_obj_set_style_text_color(w.sp_tx_lbl, (cw || mumble_ok) ? C_TEXT : C_MUTED, 0);
    lv_obj_set_style_border_color(w.sp_tx, bc, 0);
    lv_obj_set_style_bg_color(w.sp_tx, (sending || (!cw && ptt_tx)) ? lv_color_hex(0x3A1518) : C_SURF2, 0);

    // transient hint (for example "PTT needs Mumble") replaces the info text for a moment
    if (s_sp_hint && (int32_t)(lv_tick_get() - s_sp_hint_until) < 0) {
        set_text(w.sp_info, s_sp_hint);
        lv_obj_set_style_text_color(w.sp_info, C_WARN, 0);
    } else {
        s_sp_hint = nullptr;
    }
}

static void sp_timer_cb(lv_timer_t *)
{
    if (s_cur != SCR_SPECTRUM || !w.sp_canvas) return;
    snap_k4(s_k4);
    if (!s_gallery && k4::spectrum_get(s_rx, s_pf, s_pf_seq)) {
        s_pf_seq = s_pf.seq;
        sp_render(s_pf);
    }
    sp_header_update();
}

static void sp_touch_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    lv_indev_t *in = lv_indev_get_act();
    if (!in || s_k4.status != k4::Status::ONLINE || !s_k4.have_freq[s_rx] || s_sp_hzpp <= 0) return;
    lv_point_t pt;
    lv_indev_get_point(in, &pt);
    lv_area_t a;
    lv_obj_get_coords(w.sp_canvas, &a);
    lv_coord_t x = pt.x - a.x1;
    if (code == LV_EVENT_PRESSED) {
        s_sp_drag = false;
        s_sp_x0 = x;
        s_sp_f0 = s_k4.freq[s_rx];
        return;
    }
    if (code == LV_EVENT_PRESSING) {
        int dx = x - s_sp_x0;
        if (!s_sp_drag && abs(dx) > 6) s_sp_drag = true;
        if (!s_sp_drag) return;
        // Drag the spectrum like a map: moving it right tunes down.
        uint32_t step = k4::step_hz(s_k4.have_step[s_rx] ? s_k4.step[s_rx] : 2);
        int64_t f = (int64_t)s_sp_f0 - (int64_t)lround(dx * s_sp_hzpp);
        f = (f + (int64_t)step / 2) / step * step;
        if (f < 100000) f = 100000;
        if (f > 54000000) f = 54000000;
        if ((uint64_t)f != s_k4.freq[s_rx]) k4::set_freq(s_rx, (uint64_t)f);
        return;
    }
    if (code == LV_EVENT_RELEASED && !s_sp_drag) {
        // Tap: jump to the frequency under the finger.
        if (x < 0 || x >= SP_W || s_pf.nbins == 0) return;
        uint32_t span = sp_current_span(s_pf);
        double f = (double)s_pf.center_hz - span / 2.0 + (x + 0.5) * span / SP_W;
        uint32_t snap = k4::is_cw(s_k4.mode[s_rx]) ? 10 : 100;
        uint64_t fr = (uint64_t)((f + snap / 2.0) / snap) * snap;
        k4::set_freq(s_rx, fr);
    }
}

static void sp_zoom(int dir) // dir -1 = zoom in (narrower), +1 = zoom out
{
    if (s_k4.status != k4::Status::ONLINE) return;
    uint32_t cur = s_k4.span[s_rx] ? s_k4.span[s_rx] : (s_pf.tier_khz ? sp_current_span(s_pf) : 25000);
    int idx = 0;
    while (idx < kNSpans - 1 && kSpans[idx] < cur) idx++; // first span >= current
    if (dir < 0) {
        if (kSpans[idx] >= cur && idx > 0) idx--;
    } else {
        if (kSpans[idx] <= cur && idx < kNSpans - 1) idx++;
    }
    k4::set_span(s_rx, kSpans[idx]);
    s_k4.span[s_rx] = kSpans[idx];
}

// TX button on the spectrum: SSB etc. = hold-to-talk (Mumble PTT); CW = open the
// six macros over the spectrum. While the radio is sending CW, tap = stop.
static void sp_tx_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    bool cw = k4::is_cw(s_k4.mode[s_k4.split ? 1 : 0]);
    if (cw || s_k4.cw_busy) {
        if (code != LV_EVENT_CLICKED) return;
        if (s_k4.tx || s_k4.cw_busy) {
            k4::abort_tx();
            return;
        }
        if (lv_obj_has_flag(w.sp_macros, LV_OBJ_FLAG_HIDDEN)) lv_obj_clear_flag(w.sp_macros, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(w.sp_macros, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    // SSB etc.: Mumble push-to-talk. The button stays live so a press can say why
    // nothing happens (the panadapter has no room for a permanent hint).
    snap_mumble(s_snap, false);
    bool mumble_path = !store_radio_audio();
    bool m_conn = s_snap.conn == AppConn::CONNECTED;
    bool k4_on = s_k4.status == k4::Status::ONLINE;
    if (code == LV_EVENT_PRESSED)
        ESP_LOGI("ui", "pan PTT press: path %s, mumble %s%s, k4 %s", mumble_path ? "Mumble" : "K4",
                 m_conn ? "connected" : "offline", s_snap.self_mute ? " (muted)" : "", k4_on ? "online" : "offline");
    const char *why = nullptr;
    if (mumble_path && !m_conn) why = "Connect a Mumble server to talk";
    else if (mumble_path && s_snap.self_mute) why = "Mumble is muted";
    else if (!mumble_path && s_k4.relay && !s_k4.has_audio) why = "No station audio: use Mumble Audio";
    else if (!mumble_path && !k4_on) why = "The radio is not connected";
    if (why) {
        if (code == LV_EVENT_PRESSED) {
            s_sp_hint = why;
            s_sp_hint_until = lv_tick_get() + 2500;
        }
        s_ui_ptt = false;
        return;
    }
    ses_ptt_cb(e); // same push-to-talk logic as the other pages
}

static void sp_macro_cb(lv_event_t *e)
{
    radio_macro_cb(e); // sends (or stops) using the same rules as the K4 page
    lv_obj_add_flag(w.sp_macros, LV_OBJ_FLAG_HIDDEN);
}

static lv_obj_t *sp_side_btn(lv_obj_t *p, const char *t, lv_event_cb_t cb)
{
    lv_obj_t *b = mk_btn(p, t, cb, nullptr, BTN_NORMAL, 52, 30);
    lv_obj_set_style_text_font(b, &lv_font_montserrat_16, 0);
    return b;
}

static void build_spectrum()
{
    if (!s_sp_buf) {
        s_sp_buf = (lv_color_t *)heap_caps_malloc(SP_W * SP_H * sizeof(lv_color_t), MALLOC_CAP_SPIRAM);
        sp_build_palette();
    }
    snap_k4(s_k4);
    s_pf_seq = 0;
    s_sp_rx_shown = -1;
    s_sp_span = 0;
    s_sp_floor = -1;

    lv_obj_t *scr = lv_obj_create(nullptr);
    lv_obj_set_style_bg_color(scr, C_BG, 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(scr, 0, 0);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    // top bar over the canvas
    lv_obj_t *bar = lv_obj_create(scr);
    lv_obj_remove_style_all(bar);
    lv_obj_set_size(bar, SP_W, SP_TOP);
    lv_obj_set_pos(bar, 0, 0);
    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_hor(bar, 8, 0);
    lv_obj_set_style_pad_column(bar, 14, 0);
    lv_obj_clear_flag(bar, LV_OBJ_FLAG_SCROLLABLE);
    w.sp_freq = mk_label(bar, "--.---.---", &lv_font_montserrat_20, C_TEXT);
    w.sp_mode = mk_label(bar, "", &lv_font_montserrat_14, C_ACCENT2);
    w.sp_span = mk_label(bar, "", &lv_font_montserrat_12, C_MUTED);
    w.sp_info = mk_label(bar, "", &lv_font_montserrat_12, C_MUTED);
    lv_obj_t *brand = mk_label(bar, APP_TITLE_MAIN, &lv_font_montserrat_12, lv_color_hex(0x5B6375));
    lv_obj_set_flex_grow(brand, 1);
    lv_obj_set_style_text_align(brand, LV_TEXT_ALIGN_RIGHT, 0);

    // canvas
    w.sp_canvas = lv_canvas_create(scr);
    lv_canvas_set_buffer(w.sp_canvas, s_sp_buf, SP_W, SP_H, LV_IMG_CF_TRUE_COLOR);
    lv_obj_set_pos(w.sp_canvas, 0, SP_TOP + 2);
    lv_canvas_fill_bg(w.sp_canvas, lv_color_hex(0x05070B), LV_OPA_COVER);
    lv_obj_add_flag(w.sp_canvas, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(w.sp_canvas, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(w.sp_canvas, sp_touch_cb, LV_EVENT_PRESSED, nullptr);
    lv_obj_add_event_cb(w.sp_canvas, sp_touch_cb, LV_EVENT_PRESSING, nullptr);
    lv_obj_add_event_cb(w.sp_canvas, sp_touch_cb, LV_EVENT_RELEASED, nullptr);
    for (int i = 0; i < 8; i++) {
        w.sp_grid_lbl[i] = mk_label(w.sp_canvas, "", &lv_font_montserrat_12, lv_color_hex(0x7A8399));
        lv_obj_set_width(w.sp_grid_lbl[i], 46);
        lv_obj_set_style_text_align(w.sp_grid_lbl[i], LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_add_flag(w.sp_grid_lbl[i], LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(w.sp_grid_lbl[i], LV_OBJ_FLAG_CLICKABLE);
    }
    // shown when the station's radio sends no scope data (Icom below 115200 baud)
    w.sp_noscope = mk_label(w.sp_canvas, "", &lv_font_montserrat_16, C_WARN);
    lv_obj_set_width(w.sp_noscope, SP_W - 60);
    lv_label_set_long_mode(w.sp_noscope, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(w.sp_noscope, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(w.sp_noscope);
    lv_obj_add_flag(w.sp_noscope, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(w.sp_noscope, LV_OBJ_FLAG_CLICKABLE);

    // right-hand control column
    lv_obj_t *col = lv_obj_create(scr);
    lv_obj_remove_style_all(col);
    lv_obj_set_size(col, LCD_H - SP_W, LCD_W);
    lv_obj_set_pos(col, SP_W, 0);
    lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(col, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(col, LV_OBJ_FLAG_SCROLLABLE);
    sp_side_btn(col, LV_SYMBOL_LEFT, [](lv_event_t *) { show(SCR_RADIO); });
    sp_side_btn(col, LV_SYMBOL_PLUS, [](lv_event_t *) { sp_zoom(-1); });
    sp_side_btn(col, LV_SYMBOL_MINUS, [](lv_event_t *) { sp_zoom(+1); });
    // M/S: same as Main/Sub on the K4 page (A/B swap on the radio); the display stays on VFO A
    w.sp_ms = sp_side_btn(col, "M", [](lv_event_t *) {
        radio_select_vfo(s_vfo_sel ^ 1);
        s_pf_seq = 0;
    });
    w.sp_tx = mk_btn(col, nullptr, nullptr, nullptr, BTN_NORMAL, 52, 30);
    w.sp_tx_lbl = mk_label(w.sp_tx, "PTT", &lv_font_montserrat_14, C_TEXT);
    lv_obj_center(w.sp_tx_lbl);
    lv_obj_set_style_text_color(w.sp_tx_lbl, lv_color_hex(0x5B6375), LV_STATE_DISABLED);
    lv_obj_set_style_bg_color(w.sp_tx, C_SURF, LV_STATE_DISABLED);
    lv_obj_set_style_border_color(w.sp_tx, C_ACCENT, 0);
    lv_obj_set_style_border_color(w.sp_tx, C_BORDER, LV_STATE_DISABLED);
    lv_obj_add_event_cb(w.sp_tx, sp_tx_cb, LV_EVENT_ALL, nullptr);
    lv_obj_clear_flag(w.sp_tx, LV_OBJ_FLAG_SCROLL_ON_FOCUS);

    // CW macro panel, floated over the right side of the spectrum (hidden until CW is tapped)
    w.sp_macros = lv_obj_create(scr);
    lv_obj_remove_style_all(w.sp_macros);
    lv_obj_add_style(w.sp_macros, &st_card, 0);
    lv_obj_set_style_bg_opa(w.sp_macros, LV_OPA_90, 0);
    lv_obj_set_style_pad_all(w.sp_macros, 8, 0);
    lv_obj_set_style_pad_row(w.sp_macros, 6, 0);
    lv_obj_set_style_pad_column(w.sp_macros, 6, 0);
    lv_obj_set_size(w.sp_macros, 3 * 96 + 2 * 6 + 16, 2 * 40 + 6 + 16);
    lv_obj_align(w.sp_macros, LV_ALIGN_RIGHT_MID, -(LCD_H - SP_W) - 4, SP_TOP / 2);
    lv_obj_set_flex_flow(w.sp_macros, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_clear_flag(w.sp_macros, LV_OBJ_FLAG_SCROLLABLE);
    for (int i = 0; i < CW_MACROS; i++) {
        const char *t = store_radio().macro[i];
        char fb[8];
        snprintf(fb, sizeof(fb), "M%d", i + 1);
        lv_obj_t *b = mk_btn(w.sp_macros, nullptr, sp_macro_cb, (void *)(intptr_t)i, BTN_NORMAL, 96, 40);
        lv_obj_t *l = mk_label(b, t[0] ? t : fb, &lv_font_montserrat_12, t[0] ? C_TEXT : C_MUTED);
        lv_obj_set_width(l, 88);
        lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_center(l);
        if (!t[0]) lv_obj_add_state(b, LV_STATE_DISABLED);
    }
    lv_obj_add_flag(w.sp_macros, LV_OBJ_FLAG_HIDDEN);

    if (!s_sp_timer) s_sp_timer = lv_timer_create(sp_timer_cb, 50, nullptr);
    sp_header_update();
    go(scr);
}

// ---------------------------------------------------------------- FT8 PAGE (landscape)
static void build_ft8()
{
    lv_obj_t *scr = lv_obj_create(nullptr);
    lv_obj_set_style_bg_color(scr, C_BG, 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(scr, 0, 0);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    // ---- top bar
    w.ft8_back = mk_btn(scr, LV_SYMBOL_LEFT, [](lv_event_t *) { show(SCR_RADIO); }, nullptr, BTN_NORMAL, 30, 26);
    lv_obj_set_pos(w.ft8_back, 4, 2);
    w.ft8_mode8 = mk_seg(scr, "FT8", ft8_ft8_cb, 48, 26);
    lv_obj_set_pos(w.ft8_mode8, 38, 2);
    w.ft8_mode4 = mk_seg(scr, "FT4", ft8_ft4_cb, 48, 26);
    lv_obj_set_pos(w.ft8_mode4, 88, 2);
    w.ft8_def = mk_btn(scr, "Defaults", ft8_defaults_cb, nullptr, BTN_NORMAL, 76, 26);
    lv_obj_set_pos(w.ft8_def, 140, 2);
    w.ft8_band = mk_btn(scr, "20m", ft8_band_cb, nullptr, BTN_NORMAL, 54, 26);
    lv_obj_set_pos(w.ft8_band, 220, 2);
    w.ft8_dial = mk_label(scr, "--.---.---", &lv_font_montserrat_14, C_TEXT);
    lv_obj_set_pos(w.ft8_dial, 280, 6);
    w.ft8_slot = mk_label(scr, "", &lv_font_montserrat_12, C_MUTED);
    lv_obj_set_pos(w.ft8_slot, 384, 8);
    lv_obj_set_width(w.ft8_slot, 48);
    w.ft8_log = mk_label(scr, "LOG 0", &lv_font_montserrat_12, C_MUTED);
    lv_obj_set_pos(w.ft8_log, 434, 8);
    lv_obj_set_width(w.ft8_log, 56);
    w.ft8_status = mk_label(scr, "RX", &lv_font_montserrat_12, C_MUTED);
    lv_obj_set_pos(w.ft8_status, 496, 8);
    lv_obj_set_width(w.ft8_status, 140);
    lv_obj_set_style_text_align(w.ft8_status, LV_TEXT_ALIGN_RIGHT, 0);

    // ---- divider and column headers
    lv_obj_t *div = lv_obj_create(scr);
    lv_obj_remove_style_all(div);
    lv_obj_set_pos(div, 320, 32);
    lv_obj_set_size(div, 1, 136);
    lv_obj_set_style_bg_opa(div, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(div, C_BORDER, 0);
    lv_obj_clear_flag(div, LV_OBJ_FLAG_CLICKABLE);
    w.ft8_rx_hdr = mk_label(scr, "RX", &lv_font_montserrat_12, C_MUTED);
    lv_obj_set_pos(w.ft8_rx_hdr, 6, 30);
    lv_obj_t *txh = mk_label(scr, "TX", &lv_font_montserrat_12, C_MUTED);
    lv_obj_set_pos(txh, 326, 30);
    w.ft8_qso = mk_label(scr, "", &lv_font_montserrat_12, C_ACCENT2);
    lv_obj_set_pos(w.ft8_qso, 348, 30);
    lv_obj_set_width(w.ft8_qso, 286);
    lv_label_set_long_mode(w.ft8_qso, LV_LABEL_LONG_DOT);

    // ---- five RX rows (left) and five TX lines (right)
    for (int i = 0; i < 5; i++) {
        lv_obj_t *r = lv_obj_create(scr);
        lv_obj_remove_style_all(r);
        lv_obj_set_pos(r, 4, 46 + i * 18);
        lv_obj_set_size(r, 312, 17);
        lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_radius(r, 4, 0);
        lv_obj_set_style_bg_opa(r, LV_OPA_COVER, LV_STATE_PRESSED);
        lv_obj_set_style_bg_color(r, C_SURF2, LV_STATE_PRESSED);
        lv_obj_add_event_cb(r, ft8_row_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        lv_obj_t *l = mk_label(r, "", &lv_font_montserrat_12, C_TEXT);
        lv_obj_set_pos(l, 2, 1);
        lv_obj_set_width(l, 306);
        lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
        w.ft8_rx_row[i] = r;
        w.ft8_rx_lbl[i] = l;
        w.ft8_tx_lbl[i] = mk_label(scr, "", &lv_font_montserrat_12, C_TEXT);
        lv_obj_set_pos(w.ft8_tx_lbl[i], 326, 46 + i * 18);
        lv_obj_set_width(w.ft8_tx_lbl[i], 306);
        lv_label_set_long_mode(w.ft8_tx_lbl[i], LV_LABEL_LONG_DOT);
    }

    // ---- bottom controls
    w.ft8_en = mk_btn(scr, "ENABLE TX", ft8_en_cb, nullptr, BTN_NORMAL, 110, 28);
    lv_obj_set_pos(w.ft8_en, 4, 140);
    lv_obj_set_style_bg_color(w.ft8_en, lv_color_hex(0x3A1518), LV_STATE_CHECKED);
    lv_obj_set_style_border_color(w.ft8_en, C_DANGER, LV_STATE_CHECKED);
    lv_obj_set_style_text_color(w.ft8_en, lv_color_hex(0xFCA5A5), LV_STATE_CHECKED);
    w.ft8_p1 = mk_seg(scr, "1st", ft8_p1_cb, 50, 28);
    lv_obj_set_pos(w.ft8_p1, 118, 140);
    w.ft8_p2 = mk_seg(scr, "2nd", ft8_p2_cb, 50, 28);
    lv_obj_set_pos(w.ft8_p2, 170, 140);
    w.ft8_cq = mk_btn(scr, "Call CQ", ft8_cq_cb, nullptr, BTN_ACCENT, 82, 28);
    lv_obj_set_pos(w.ft8_cq, 224, 140);
    w.ft8_stop = mk_btn(scr, "Stop", ft8_stop_cb, nullptr, BTN_DANGER, 62, 28);
    lv_obj_set_pos(w.ft8_stop, 310, 140);
    w.ft8_note = mk_label(scr, "", &lv_font_montserrat_12, C_MUTED);
    lv_obj_set_pos(w.ft8_note, 378, 146);
    lv_obj_set_width(w.ft8_note, 258);
    lv_label_set_long_mode(w.ft8_note, LV_LABEL_LONG_DOT);

    ft8_update();
    go(scr);
}

// ---------------------------------------------------------------- FT8 DEFAULTS (landscape)
static void build_ft8def()
{
    if (!s_ft8_def_loaded) {
        rsp::Ft8State s;
        snap_ft8(s);
        strlcpy(s_ft8_def_grid, s.grid, sizeof(s_ft8_def_grid));
        if (s.has_defaults) {
            if (s.tx_hz >= 200 && s.tx_hz <= 2900) s_ft8_def_hz = s.tx_hz;
            if (s.retries >= 1 && s.retries <= 10) s_ft8_def_retries = s.retries;
            s_ft8_def_autolog = s.auto_log;
        }
        s_ft8_def_loaded = true;
    }

    lv_obj_t *scr = lv_obj_create(nullptr);
    lv_obj_set_style_bg_color(scr, C_BG, 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(scr, 0, 0);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    bool need = s_ft8_def_need_grid || !ft8_grid_ok(s_ft8_def_grid);
    lv_obj_t *t = mk_label(scr, need ? "Set MY GRID, then tap Save" : "FT8 sequence defaults",
                           &lv_font_montserrat_16, need ? C_WARN : C_TEXT);
    lv_obj_set_pos(t, 8, 8);
    w.ft8d_call = mk_label(scr, "", &lv_font_montserrat_12, C_MUTED);
    lv_obj_set_pos(w.ft8d_call, 280, 12);
    lv_obj_set_width(w.ft8d_call, 224);
    lv_obj_set_style_text_align(w.ft8d_call, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_t *l = mk_label(scr, "MY GRID", &lv_font_montserrat_12, C_MUTED);
    lv_obj_set_pos(l, 8, 40);
    w.ft8d_grid = mk_btn(scr, "", ft8d_grid_cb, nullptr, BTN_NORMAL, 130, 32);
    lv_obj_set_pos(w.ft8d_grid, 8, 56);
    l = mk_label(scr, "TX AUDIO (Hz)", &lv_font_montserrat_12, C_MUTED);
    lv_obj_set_pos(l, 8, 96);
    lv_obj_t *m = mk_btn(scr, "-", ft8d_hz_cb, (void *)(intptr_t)-1, BTN_NORMAL, 34, 30);
    lv_obj_set_pos(m, 8, 112);
    w.ft8d_hz_lbl = mk_label(scr, "1500", &lv_font_montserrat_14, C_TEXT);
    lv_obj_set_pos(w.ft8d_hz_lbl, 46, 120);
    lv_obj_set_width(w.ft8d_hz_lbl, 56);
    lv_obj_set_style_text_align(w.ft8d_hz_lbl, LV_TEXT_ALIGN_CENTER, 0);
    m = mk_btn(scr, "+", ft8d_hz_cb, (void *)(intptr_t)1, BTN_NORMAL, 34, 30);
    lv_obj_set_pos(m, 106, 112);

    l = mk_label(scr, "RETRIES", &lv_font_montserrat_12, C_MUTED);
    lv_obj_set_pos(l, 160, 40);
    m = mk_btn(scr, "-", ft8d_retry_cb, (void *)(intptr_t)-1, BTN_NORMAL, 34, 30);
    lv_obj_set_pos(m, 160, 56);
    w.ft8d_retry_lbl = mk_label(scr, "5", &lv_font_montserrat_14, C_TEXT);
    lv_obj_set_pos(w.ft8d_retry_lbl, 198, 64);
    lv_obj_set_width(w.ft8d_retry_lbl, 40);
    lv_obj_set_style_text_align(w.ft8d_retry_lbl, LV_TEXT_ALIGN_CENTER, 0);
    m = mk_btn(scr, "+", ft8d_retry_cb, (void *)(intptr_t)1, BTN_NORMAL, 34, 30);
    lv_obj_set_pos(m, 242, 56);

    w.ft8d_auto = lv_switch_create(scr);
    lv_obj_set_size(w.ft8d_auto, 44, 24);
    lv_obj_set_pos(w.ft8d_auto, 320, 56);
    lv_obj_set_style_bg_color(w.ft8d_auto, C_ACCENT, (lv_style_selector_t)LV_PART_INDICATOR | LV_STATE_CHECKED);
    lv_obj_add_event_cb(w.ft8d_auto, ft8d_auto_cb, LV_EVENT_VALUE_CHANGED, nullptr);
    w.ft8d_auto_lbl = mk_label(scr, "", &lv_font_montserrat_12, C_MUTED);
    lv_obj_set_pos(w.ft8d_auto_lbl, 372, 62);

    m = mk_btn(scr, "Save", ft8d_save_cb, nullptr, BTN_ACCENT, 100, 32);
    lv_obj_set_pos(m, 320, 112);
    m = mk_btn(scr, "Cancel", ft8d_cancel_cb, nullptr, BTN_NORMAL, 90, 32);
    lv_obj_set_pos(m, 428, 112);

    w.ft8d_msg = mk_label(scr, "", &lv_font_montserrat_12, C_MUTED);
    lv_obj_set_pos(w.ft8d_msg, 8, 154);
    lv_obj_set_width(w.ft8d_msg, 496);
    lv_label_set_long_mode(w.ft8d_msg, LV_LABEL_LONG_DOT);

    ft8d_refresh();
    go(scr);
}

// ---------------------------------------------------------------- K4 RADIO SETTINGS
static void mk_value_row(lv_obj_t *p, const char *label, const char *value, const char *placeholder,
                         lv_event_cb_t cb, void *ud)
{
    lv_obj_t *c = lv_obj_create(p);
    lv_obj_remove_style_all(c);
    lv_obj_add_style(c, &st_card, 0);
    lv_obj_add_style(c, &st_btn_pr, LV_STATE_PRESSED);
    lv_obj_set_size(c, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_all(c, 8, 0);
    lv_obj_set_style_pad_left(c, 10, 0);
    lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(c, 2, 0);
    lv_obj_clear_flag(c, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(c, cb, LV_EVENT_CLICKED, ud);
    mk_label(c, label, &lv_font_montserrat_12, C_MUTED);
    bool empty = !value || !value[0];
    lv_obj_t *v = mk_label(c, empty ? placeholder : value, &lv_font_montserrat_14,
                           empty ? lv_color_hex(0x5B6375) : C_TEXT);
    lv_obj_set_width(v, LV_PCT(100));
    lv_label_set_long_mode(v, LV_LABEL_LONG_DOT);
}

static void radioset_field_cb(lv_event_t *e)
{
    int f = (int)(intptr_t)lv_event_get_user_data(e);
    RadioCfg &r = store_radio_mut();
    if (f >= 10 && f < 10 + CW_MACROS) {
        static int s_macro_idx;
        s_macro_idx = f - 10;
        char t[24];
        snprintf(t, sizeof(t), "CW macro %d", s_macro_idx + 1);
        open_text(t, r.macro[s_macro_idx], false, false, CW_MACRO_LEN, [](const char *v) {
            // Stored upper case; ';' is the CAT terminator so it is dropped.
            char *d = store_radio_mut().macro[s_macro_idx];
            size_t n = 0;
            for (const char *p = v; *p && n < CW_MACRO_LEN; p++) {
                char c = *p;
                if (c == ';') continue;
                if (c >= 'a' && c <= 'z') c -= 32;
                d[n++] = c;
            }
            d[n] = 0;
            store_save_radio();
        });
    }
}

static void build_radioset()
{
    lv_obj_t *scr = mk_screen();
    lv_obj_set_style_pad_row(scr, 6, 0);
    lv_obj_add_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    mk_header(scr, "CW macros", [](lv_event_t *) { show(s_radioset_return); });
    const RadioCfg &r = store_radio();
    for (int i = 0; i < CW_MACROS; i++) {
        char l[12];
        snprintf(l, sizeof(l), "MACRO %d", i + 1);
        const char *mv = s_gallery ? kGalleryMacros[i] : r.macro[i];
        mk_value_row(scr, l, mv, "(empty)", radioset_field_cb, (void *)(intptr_t)(10 + i));
    }
    char u[80];
    const char *ip = s_gallery ? "192.168.88.210" : (wifi_mgr_connected() ? wifi_mgr_ip() : "<stick address>");
    snprintf(u, sizeof(u), "The station, relay and Mumble server are set up at http://%s", ip);
    lv_obj_t *hint = mk_label(scr, u, &lv_font_montserrat_12, lv_color_hex(0x5B6375));
    lv_obj_set_width(hint, LV_PCT(100));
    lv_label_set_long_mode(hint, LV_LABEL_LONG_WRAP);
    go(scr);
}

// ---------------------------------------------------------------- ROTATOR MAP (portrait)
#define ROT_MAP_SZ 156
static lv_color_t *s_rot_buf = nullptr;
static uint32_t s_rot_last_seq = 0xFFFFFFFFu;
static char s_rot_sel_id[16] = "";
static char s_rot_drag_id[16] = "";
static char s_rot_over_id[16] = "";
static char s_rot_btn_id[4][16] = {};
static char s_rot_deg[4] = ""; // typed bearing, 0-359
static int s_rot_drag = -1;
static float s_rot_over_az = 0;
static uint32_t s_rot_release_seq = 0, s_rot_over_until = 0;
static const uint32_t kRotColors[4] = {0x38BDF8, 0xF59E0B, 0x22C55E, 0xE879F9};
static const char *const kPresetNames[6] = {"Europe", "S. America", "Caribbean", "Africa", "Asia", "VK / ZL"};
// Coarse coastline outlines (latitude, longitude pairs) for the azimuthal-equidistant map.
static const float kGeoNA[] = {70,-140, 68,-165, 60,-165, 58,-152, 55,-130, 48,-125, 32,-117, 23,-110, 15,-92, 9,-84,
                               20,-87, 21,-97, 29,-90, 25,-81, 35,-75, 45,-60, 52,-55, 60,-64, 70,-80, 75,-100, 70,-140};
static const float kGeoGreenland[] = {83,-35, 81,-15, 70,-20, 60,-45, 65,-55, 75,-60, 80,-45, 83,-35};
static const float kGeoSA[] = {12,-72, 10,-60, 5,-50, -5,-35, -22,-40, -35,-55, -52,-68, -55,-72, -40,-73, -20,-70, -5,-80, 5,-78, 12,-72};
static const float kGeoEurope[] = {71,25, 70,10, 60,5, 50,-5, 43,-9, 36,-5, 37,15, 40,26, 48,30, 60,30, 71,25};
static const float kGeoUK[] = {60,-2, 54,-1, 51,1, 54,-5, 58,-5, 60,-2};
static const float kGeoAfrica[] = {37,-5, 35,10, 32,25, 22,35, 12,43, 10,50, 0,42, -12,40, -25,33, -35,20, -34,18,
                                  -20,12, -5,9, 5,-5, 15,-16, 28,-13, 37,-5};
static const float kGeoMadagascar[] = {-12,49, -20,49, -25,45, -18,44, -12,49};
static const float kGeoAsia[] = {70,30, 72,60, 75,100, 73,140, 65,170, 60,160, 55,140, 45,140, 35,128, 22,120, 10,105, 1,103,
                                8,78, 22,68, 25,55, 15,45, 12,35, 30,35, 42,30, 55,45, 70,30};
static const float kGeoIndia[] = {25,68, 30,78, 22,90, 12,80, 8,77, 20,70, 25,68};
static const float kGeoJapan[] = {45,142, 40,140, 33,132, 31,130, 36,136, 42,141, 45,142};
static const float kGeoAus[] = {-11,132, -12,142, -20,149, -35,150, -38,145, -35,130, -32,115, -22,114, -18,122, -11,132};
static const float kGeoNZ[] = {-35,174, -43,172, -47,167, -42,170, -36,173, -35,174};
static const float kGeoBorneo[] = {6,116, 7,119, 1,118, -4,115, 1,110, 4,114, 6,116};
struct GeoPoly { const float *p; int n; };
static const GeoPoly kGeos[] = {
    {kGeoNA, 21}, {kGeoGreenland, 8}, {kGeoSA, 13}, {kGeoEurope, 11}, {kGeoUK, 6}, {kGeoAfrica, 17}, {kGeoMadagascar, 5},
    {kGeoAsia, 21}, {kGeoIndia, 7}, {kGeoJapan, 7}, {kGeoAus, 10}, {kGeoNZ, 6}, {kGeoBorneo, 7}
};

static float rot_rho(int i) { return 66.0f - i * 15.0f; }

static void rot_px(int x, int y, uint32_t c)
{
    if (!s_rot_buf || x < 0 || y < 0 || x >= ROT_MAP_SZ || y >= ROT_MAP_SZ) return;
    ((lv_color_t *)s_rot_buf)[y * ROT_MAP_SZ + x] = lv_color_hex(c);
}

static void rot_line(float x0, float y0, float x1, float y1, uint32_t c)
{
    float dx = x1 - x0, dy = y1 - y0;
    int n = (int)(fabsf(dx) > fabsf(dy) ? fabsf(dx) : fabsf(dy));
    if (n < 1) n = 1;
    for (int i = 0; i <= n; i++) {
        float t = (float)i / n;
        rot_px((int)lroundf(x0 + dx * t), (int)lroundf(y0 + dy * t), c);
    }
}

static void rot_circle(float cx, float cy, float r, uint32_t c)
{
    int n = (int)(r * 8.0f) + 32;
    for (int i = 0; i < n; i++) {
        float a = 2.0f * (float)M_PI * i / n;
        rot_px((int)lroundf(cx + r * cosf(a)), (int)lroundf(cy + r * sinf(a)), c);
    }
}

static int rot_edge(float ax, float ay, float bx, float by, float px, float py)
{
    float v = (px - ax) * (by - ay) - (py - ay) * (bx - ax);
    return v > 0 ? 1 : v < 0 ? -1 : 0;
}

static void rot_tri(float px, float py, float dirx, float diry, uint32_t c)
{
    // tip points outward; base sits behind the grab point
    float tx = px + dirx * 8.0f, ty = py + diry * 8.0f;
    float bx = px - dirx * 4.0f, by = py - diry * 4.0f;
    float qx = -diry * 6.0f, qy = dirx * 6.0f;
    float x1 = bx + qx, y1 = by + qy, x2 = bx - qx, y2 = by - qy;
    int minx = (int)floorf(fminf(tx, fminf(x1, x2))), maxx = (int)ceilf(fmaxf(tx, fmaxf(x1, x2)));
    int miny = (int)floorf(fminf(ty, fminf(y1, y2))), maxy = (int)ceilf(fmaxf(ty, fmaxf(y1, y2)));
    for (int y = miny; y <= maxy; y++) {
        for (int x = minx; x <= maxx; x++) {
            int a = rot_edge(tx, ty, x1, y1, (float)x + 0.5f, (float)y + 0.5f);
            int b = rot_edge(x1, y1, x2, y2, (float)x + 0.5f, (float)y + 0.5f);
            int d = rot_edge(x2, y2, tx, ty, (float)x + 0.5f, (float)y + 0.5f);
            if ((a >= 0 && b >= 0 && d >= 0) || (a <= 0 && b <= 0 && d <= 0)) rot_px(x, y, c);
        }
    }
}

static float rot_display_az(const rsp::RotatorList &rl, int i)
{
    if (s_rot_over_id[0] && strcmp(rl.rot[i].id, s_rot_over_id) == 0) return s_rot_over_az;
    return rl.rot[i].az;
}

static int rot_find_id(const rsp::RotatorList &rl, const char *id)
{
    if (!id || !id[0]) return -1;
    for (int i = 0; i < rl.n; i++)
        if (strcmp(rl.rot[i].id, id) == 0) return i;
    return -1;
}

static int rot_sel_index(const rsp::RotatorList &rl)
{
    if (rl.n <= 0) return -1;
    int idx = rot_find_id(rl, s_rot_sel_id);
    if (idx >= 0) return idx;
    // First run, or the selected rotator is gone: use the first one.
    if (rl.rot[0].id[0]) strlcpy(s_rot_sel_id, rl.rot[0].id, sizeof(s_rot_sel_id));
    return 0;
}

static void rot_select(int i, const rsp::RotatorList &rl)
{
    if (i < 0 || i >= rl.n) return;
    strlcpy(s_rot_sel_id, rl.rot[i].id, sizeof(s_rot_sel_id));
}

static void rot_draw()
{
    if (!s_rot_buf || !w.rot_map) return;
    for (int i = 0; i < ROT_MAP_SZ * ROT_MAP_SZ; i++) ((lv_color_t *)s_rot_buf)[i] = lv_color_hex(0x0E1320);
    const float cx = 78.0f, cy = 78.0f;
    rot_circle(cx, cy, 74.0f, 0x3B4660);
    rot_circle(cx, cy, 50.0f, 0x263044);
    rot_circle(cx, cy, 26.0f, 0x263044);
    for (int a = 0; a < 360; a += 30) {
        float r = a * (float)M_PI / 180.0f;
        rot_line(cx + sinf(r) * (a % 90 == 0 ? 66.0f : 71.0f), cy - cosf(r) * (a % 90 == 0 ? 66.0f : 71.0f),
                 cx + sinf(r) * 74.0f, cy - cosf(r) * 74.0f, 0x3B4660);
    }
    rot_line(cx - 74, cy, cx + 74, cy, 0x1D2638);
    rot_line(cx, cy - 74, cx, cy + 74, 0x1D2638);
    rsp::RotatorList rl;
    snap_rotators(rl);
    // Azimuthal-equidistant coastline projection centred on the station.
    if (rl.has_loc) {
        const float DEG = (float)M_PI / 180.0f;
        float p1 = rl.lat * DEG;
        auto project = [&](float lat, float lon, float &ox, float &oy) -> bool {
            float p = lat * DEG, dl = (lon - rl.lon) * DEG;
            float c = acosf(fmaxf(-1.0f, fminf(1.0f, sinf(p1) * sinf(p) + cosf(p1) * cosf(p) * cosf(dl))));
            float s = sinf(c);
            if (fabsf(s) < 0.015f) return false;
            float k = c / s * (74.0f / (float)M_PI);
            ox = 78.0f + k * cosf(p) * sinf(dl);
            oy = 78.0f - k * (cosf(p1) * sinf(p) - sinf(p1) * cosf(p) * cosf(dl));
            return true;
        };
        for (const GeoPoly &g : kGeos) {
            for (int j = 0; j + 3 < g.n * 2; j += 2) {
                float x0, y0, x1, y1;
                if (project(g.p[j], g.p[j + 1], x0, y0) && project(g.p[j + 2], g.p[j + 3], x1, y1))
                    rot_line(x0, y0, x1, y1, 0x3D5875);
            }
        }
    }
    for (int i = 0; i < rl.n && i < 4; i++) {
        if (!rl.rot[i].has_az || !rl.rot[i].online) continue;
        float az = rot_display_az(rl, i);
        float rad = az * (float)M_PI / 180.0f;
        float dx = sinf(rad), dy = -cosf(rad);
        float rho = rot_rho(i);
        bool dragging = s_rot_drag >= 0 && s_rot_drag_id[0] && strcmp(rl.rot[i].id, s_rot_drag_id) == 0;
        if (rl.rot[i].has_target && !dragging) {
            float tr = rl.rot[i].target * (float)M_PI / 180.0f;
            float tx = cx + sinf(tr) * (rho - 10.0f), ty = cy - cosf(tr) * (rho - 10.0f);
            rot_line(cx + sinf(tr) * (rho - 15.0f), cy - cosf(tr) * (rho - 15.0f), tx, ty, 0x94A3B8);
        }
        rot_line(cx, cy, cx + dx * (rho - 4.0f), cy + dy * (rho - 4.0f), kRotColors[i]);
        rot_tri(cx + dx * rho, cy + dy * rho, dx, dy, kRotColors[i]);
    }
    for (int yy = -2; yy <= 2; yy++)
        for (int xx = -2; xx <= 2; xx++)
            if (xx * xx + yy * yy <= 5) rot_px(78 + xx, 78 + yy, 0xE7E9EF);
    lv_obj_invalidate(w.rot_map);
}

static int rot_hit(float x, float y, const rsp::RotatorList &rl)
{
    const float cx = 78.0f, cy = 78.0f;
    int best = -1;
    float bestd = 13.0f * 13.0f;
    for (int i = 0; i < rl.n && i < 4; i++) {
        if (!rl.rot[i].has_az || !rl.rot[i].online) continue;
        float a = rot_display_az(rl, i) * (float)M_PI / 180.0f;
        float r = rot_rho(i);
        float px = cx + sinf(a) * r, py = cy - cosf(a) * r;
        float d = (px - x) * (px - x) + (py - y) * (py - y);
        if (d < bestd) { bestd = d; best = i; }
    }
    return best;
}

static void rot_map_cb(lv_event_t *e)
{
    if (!w.rot_map) return;
    lv_event_code_t code = lv_event_get_code(e);
    lv_indev_t *in = lv_indev_get_act();
    if (!in) return;
    lv_point_t pt;
    lv_indev_get_point(in, &pt);
    lv_area_t a;
    lv_obj_get_coords(w.rot_map, &a);
    float x = (float)(pt.x - a.x1), y = (float)(pt.y - a.y1);
    rsp::RotatorList rl;
    snap_rotators(rl);
    if (code == LV_EVENT_PRESSED) {
        s_rot_drag = rot_hit(x, y, rl);
        if (s_rot_drag >= 0) {
            rot_select(s_rot_drag, rl);
            strlcpy(s_rot_drag_id, rl.rot[s_rot_drag].id, sizeof(s_rot_drag_id));
            strlcpy(s_rot_over_id, rl.rot[s_rot_drag].id, sizeof(s_rot_over_id));
            s_rot_over_az = rl.rot[s_rot_drag].az;
            rotator_update();
        }
    } else if (code == LV_EVENT_PRESSING && s_rot_drag >= 0) {
        float dx = x - 78.0f, dy = y - 78.0f;
        if (dx * dx + dy * dy > 64.0f) {
            float deg = atan2f(dx, -dy) * 180.0f / (float)M_PI;
            if (deg < 0) deg += 360.0f;
            s_rot_over_az = deg;
            rot_draw();
        }
    } else if ((code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) && s_rot_drag >= 0) {
        int idx = rot_find_id(rl, s_rot_drag_id);
        s_rot_drag = -1;
        if (idx >= 0 && rl.rot[idx].id[0]) {
            rsp::rotator_goto(rl.rot[idx].id, s_rot_over_az);
            s_rot_release_seq = rl.seq;
            s_rot_over_until = lv_tick_get() + 5000;
            strlcpy(s_rot_over_id, rl.rot[idx].id, sizeof(s_rot_over_id));
        } else {
            s_rot_over_id[0] = 0;
        }
        rotator_update();
    }
}

static void rot_sel_cb(lv_event_t *e)
{
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    if (i < 0 || i >= 4) return;
    rsp::RotatorList rl;
    snap_rotators(rl);
    int idx = rot_find_id(rl, s_rot_btn_id[i]);
    if (idx >= 0) rot_select(idx, rl);
    rotator_update();
}

static void rot_preset_cb(lv_event_t *e)
{
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    rsp::RotatorList rl;
    snap_rotators(rl);
    int sel = rot_sel_index(rl);
    if (sel < 0 || i < 0 || i >= rl.npresets) return;
    if (!rl.rot[sel].online) return;
    rsp::rotator_goto(rl.rot[sel].id, rl.preset_az[i]);
}

static void rot_stop_cb(lv_event_t *)
{
    rsp::RotatorList rl;
    snap_rotators(rl);
    int sel = rot_sel_index(rl);
    if (sel >= 0) rsp::rotator_stop(rl.rot[sel].id);
}

static bool rot_deg_valid(int *out)
{
    if (!s_rot_deg[0]) return false;
    int v = 0;
    for (const char *p = s_rot_deg; *p; p++) {
        if (*p < '0' || *p > '9') return false;
        v = v * 10 + (*p - '0');
    }
    if (v < 0 || v > 359) return false;
    if (out) *out = v;
    return true;
}

static void rot_deg_cb(lv_event_t *)
{
    open_text("Bearing (0-359)", s_rot_deg, false, true, 3, [](const char *v) {
        strlcpy(s_rot_deg, v, sizeof(s_rot_deg));
    });
}

static void rot_go_cb(lv_event_t *)
{
    rsp::RotatorList rl;
    snap_rotators(rl);
    int sel = rot_sel_index(rl);
    int deg = 0;
    if (sel < 0 || !rl.rot[sel].online || !rot_deg_valid(&deg)) return;
    rsp::rotator_goto(rl.rot[sel].id, (float)deg);
    s_rot_release_seq = rl.seq;
    s_rot_over_until = lv_tick_get() + 5000;
    strlcpy(s_rot_over_id, rl.rot[sel].id, sizeof(s_rot_over_id));
    s_rot_over_az = (float)deg;
    rotator_update();
}

static void build_rotor()
{
    lv_obj_t *scr = mk_screen();
    lv_obj_set_style_pad_row(scr, 6, 0);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    mk_header(scr, "Rotator", [](lv_event_t *) { show(SCR_SETTINGS); });

    // Rotator picker: one full-width button per rotator, stacked, so long names fit.
    lv_obj_t *selcol = mk_box(scr, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_height(selcol, LV_SIZE_CONTENT);
    lv_obj_set_flex_align(selcol, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(selcol, 4, 0);
    for (int i = 0; i < 4; i++) {
        lv_obj_t *b = mk_btn(selcol, nullptr, rot_sel_cb, (void *)(intptr_t)i, BTN_NORMAL, LV_PCT(100), 30);
        w.rot_sel_btn[i] = b;
        w.rot_sel_lbl[i] = mk_label(b, "R", &lv_font_montserrat_12, C_TEXT);
        lv_obj_set_width(w.rot_sel_lbl[i], CW - 12);
        lv_label_set_long_mode(w.rot_sel_lbl[i], LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_align(w.rot_sel_lbl[i], LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_center(w.rot_sel_lbl[i]);
        lv_obj_add_flag(b, LV_OBJ_FLAG_HIDDEN);
    }

    // azimuthal equidistant map; stations at the centre
    lv_obj_t *map_wrap = mk_box(scr, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_height(map_wrap, ROT_MAP_SZ);
    lv_obj_set_flex_align(map_wrap, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    w.rot_map = lv_canvas_create(map_wrap);
    if (!s_rot_buf) {
        s_rot_buf = (lv_color_t *)heap_caps_malloc(ROT_MAP_SZ * ROT_MAP_SZ * sizeof(lv_color_t), MALLOC_CAP_SPIRAM);
        if (!s_rot_buf) s_rot_buf = (lv_color_t *)heap_caps_malloc(ROT_MAP_SZ * ROT_MAP_SZ * sizeof(lv_color_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    }
    if (s_rot_buf) lv_canvas_set_buffer(w.rot_map, s_rot_buf, ROT_MAP_SZ, ROT_MAP_SZ, LV_IMG_CF_TRUE_COLOR);
    lv_obj_set_size(w.rot_map, ROT_MAP_SZ, ROT_MAP_SZ);
    lv_obj_add_flag(w.rot_map, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(w.rot_map, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(w.rot_map, rot_map_cb, LV_EVENT_PRESSED, nullptr);
    lv_obj_add_event_cb(w.rot_map, rot_map_cb, LV_EVENT_PRESSING, nullptr);
    lv_obj_add_event_cb(w.rot_map, rot_map_cb, LV_EVENT_RELEASED, nullptr);
    lv_obj_add_event_cb(w.rot_map, rot_map_cb, LV_EVENT_PRESS_LOST, nullptr);

    w.rot_info = mk_label(scr, "Waiting for rotator data", &lv_font_montserrat_12, C_TEXT);
    lv_obj_set_width(w.rot_info, LV_PCT(100));
    lv_obj_set_style_text_align(w.rot_info, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(w.rot_info, LV_LABEL_LONG_DOT);

    // Bearing entry: type 0-359 in the text box, then GO.
    lv_obj_t *brow = mk_box(scr, LV_FLEX_FLOW_ROW);
    lv_obj_set_height(brow, 34);
    lv_obj_set_flex_align(brow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(brow, 6, 0);
    w.rot_deg = lv_textarea_create(brow);
    lv_textarea_set_one_line(w.rot_deg, true);
    lv_textarea_set_max_length(w.rot_deg, 3);
    lv_textarea_set_accepted_chars(w.rot_deg, "0123456789");
    lv_textarea_set_placeholder_text(w.rot_deg, "0-359");
    lv_textarea_set_text(w.rot_deg, s_rot_deg);
    lv_obj_set_size(w.rot_deg, 100, 34);
    lv_obj_set_style_bg_color(w.rot_deg, C_SURF, 0);
    lv_obj_set_style_bg_opa(w.rot_deg, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(w.rot_deg, C_BORDER, 0);
    lv_obj_set_style_border_width(w.rot_deg, 2, 0);
    lv_obj_set_style_radius(w.rot_deg, 10, 0);
    lv_obj_set_style_text_color(w.rot_deg, C_TEXT, 0);
    lv_obj_set_style_text_font(w.rot_deg, &lv_font_montserrat_16, 0);
    lv_obj_set_style_pad_hor(w.rot_deg, 10, 0);
    lv_obj_set_style_pad_ver(w.rot_deg, 0, 0);
    lv_obj_set_style_bg_color(w.rot_deg, C_SURF, LV_STATE_DISABLED);
    lv_obj_set_style_text_color(w.rot_deg, lv_color_hex(0x5B6375), LV_STATE_DISABLED);
    lv_obj_set_style_border_color(w.rot_deg, C_BORDER, LV_STATE_DISABLED);
    lv_obj_add_event_cb(w.rot_deg, rot_deg_cb, LV_EVENT_CLICKED, nullptr);
    w.rot_go = mk_btn(brow, "GO", rot_go_cb, nullptr, BTN_ACCENT, 50, 34);
    w.rot_go_lbl = lv_obj_get_child(w.rot_go, 0);
    add_off_style(w.rot_go, w.rot_go_lbl);

    w.rot_stop = mk_btn(scr, "STOP", rot_stop_cb, nullptr, BTN_DANGER, LV_PCT(100), 34);

    mk_section(scr, "PRESET DIRECTION");
    lv_obj_t *grid = mk_box(scr, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_height(grid, 104);
    lv_obj_set_flex_align(grid, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(grid, 5, 0);
    for (int i = 0; i < 6; i++) {
        lv_obj_t *b = mk_btn(grid, kPresetNames[i], rot_preset_cb, (void *)(intptr_t)i, BTN_NORMAL, 75, 31);
        lv_obj_set_style_text_font(b, &lv_font_montserrat_12, 0);
        w.rot_preset[i] = b;
    }
    s_rot_last_seq = 0xFFFFFFFFu;
    s_rot_drag = -1;
    s_rot_drag_id[0] = 0;
    s_rot_over_id[0] = 0;
    s_rot_release_seq = 0;
    s_rot_over_until = 0;
    rotator_update();
    go(scr);
}

static void rotator_update()
{
    rsp::RotatorList rl;
    snap_rotators(rl);
    if (s_rot_over_id[0] && s_rot_drag < 0 &&
        ((s_rot_release_seq && rl.seq != s_rot_release_seq) || (s_rot_over_until && (int32_t)(lv_tick_get() - s_rot_over_until) >= 0))) {
        s_rot_over_id[0] = 0;
        s_rot_over_until = 0;
    }
    int sel = rot_sel_index(rl);
    for (int i = 0; i < 4; i++) {
        if (i >= rl.n) s_rot_btn_id[i][0] = 0;
        else strlcpy(s_rot_btn_id[i], rl.rot[i].id, sizeof(s_rot_btn_id[i]));
        lv_obj_t *b = w.rot_sel_btn[i];
        if (!b) continue;
        set_hidden(b, i >= rl.n);
        if (i >= rl.n) continue;
        set_text(w.rot_sel_lbl[i], rl.rot[i].name[0] ? rl.rot[i].name : "Rotor");
        bool is_sel = i == sel;
        lv_obj_set_style_bg_color(b, is_sel ? lv_color_hex(0x2B2350) : C_SURF2, 0);
        lv_obj_set_style_border_color(b, is_sel ? C_ACCENT : C_BORDER, 0);
    }
    char b[96];
    if (rl.n == 0) {
        snprintf(b, sizeof(b), "No rotators set up at the station");
    } else {
        const rsp::RotatorInfo &r = rl.rot[sel];
        if (!r.online) snprintf(b, sizeof(b), "%s: %s", r.name, r.error[0] ? r.error : "offline");
        else if (r.has_target) snprintf(b, sizeof(b), "%s  %.1f\xc2\xb0  ->  %.1f\xc2\xb0", r.name, (double)rot_display_az(rl, sel), (double)r.target);
        else snprintf(b, sizeof(b), "%s  %.1f\xc2\xb0", r.name, (double)rot_display_az(rl, sel));
    }
    set_text(w.rot_info, b);
    if (w.rot_deg) {
        const char *cur = lv_textarea_get_text(w.rot_deg);
        if (!cur || strcmp(cur, s_rot_deg) != 0) lv_textarea_set_text(w.rot_deg, s_rot_deg);
    }
    int deg = 0;
    bool ron = sel >= 0 && rl.rot[sel].online;
    set_disabled(w.rot_deg, !ron);
    set_off(w.rot_go, w.rot_go_lbl, !ron || !rot_deg_valid(&deg));
    set_disabled(w.rot_stop, sel < 0 || !rl.rot[sel].online);
    for (int i = 0; i < 6; i++) set_disabled(w.rot_preset[i], sel < 0 || i >= rl.npresets || !rl.rot[sel].online);
    if (rl.seq != s_rot_last_seq || s_rot_drag >= 0) {
        s_rot_last_seq = rl.seq;
        rot_draw();
    }
}

// ---------------------------------------------------------------- AMPLIFIER (landscape 640 x 172)
static void amp_btn_cb(lv_event_t *e)
{
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    rsp::AmpState a;
    snap_amp(a);
    if (!a.present || !a.online) return;
    // The 2K-FA has no station power control (its POWER button is hidden).
    if (i == 0 && strcmp(a.kind, "spe2kfa") == 0) return;
    switch (i) {
    case 0: rsp::amp_cmd(a.power ? "power_off" : "power_on"); break;
    case 1: rsp::amp_cmd(a.operate ? "standby" : "operate"); break;
    case 2: if (a.operate) rsp::amp_cmd("tune"); break;
    case 3: rsp::amp_cmd(a.atu ? "atu_off" : "atu_on"); break;
    case 4:
        if (strcmp(a.kind, "kpa1500") == 0) rsp::amp_cmd(a.antenna == 1 ? "antenna2" : "antenna1");
        else if (strcmp(a.kind, "spe2kfa") == 0) rsp::amp_cmd("antenna");
        break;
    case 5: rsp::amp_cmd("reset"); break;
    case 6: rsp::amp_cmd("tune_cancel"); break;
    case 7: rsp::amp_cmd("band_down"); break;
    case 8: rsp::amp_cmd("band_up"); break;
    case 9: rsp::amp_cmd("input"); break;
    default: break;
    }
}

static void build_amp()
{
    lv_obj_t *scr = lv_obj_create(nullptr);
    lv_obj_set_style_bg_color(scr, C_BG, 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(scr, 0, 0);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *back = mk_btn(scr, LV_SYMBOL_LEFT, [](lv_event_t *) { show(SCR_SETTINGS); }, nullptr, BTN_NORMAL, 30, 26);
    lv_obj_set_pos(back, 4, 2);
    w.amp_title = mk_label(scr, "Amplifier", &lv_font_montserrat_16, C_TEXT);
    lv_obj_set_pos(w.amp_title, 40, 5);
    lv_obj_set_width(w.amp_title, 160);
    lv_label_set_long_mode(w.amp_title, LV_LABEL_LONG_DOT);
    w.amp_led = lv_obj_create(scr);
    lv_obj_remove_style_all(w.amp_led);
    lv_obj_set_pos(w.amp_led, 208, 10);
    lv_obj_set_size(w.amp_led, 10, 10);
    lv_obj_set_style_radius(w.amp_led, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(w.amp_led, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(w.amp_led, lv_color_hex(0x3A4150), 0);
    w.amp_status = mk_label(scr, "", &lv_font_montserrat_14, C_TEXT);
    lv_obj_set_pos(w.amp_status, 224, 6);
    lv_obj_set_width(w.amp_status, 200);
    lv_label_set_long_mode(w.amp_status, LV_LABEL_LONG_DOT);

    lv_obj_t *card = lv_obj_create(scr);
    lv_obj_remove_style_all(card);
    lv_obj_add_style(card, &st_card, 0);
    lv_obj_set_style_pad_all(card, 0, 0);
    lv_obj_set_pos(card, 4, 32);
    lv_obj_set_size(card, 190, 136);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *fw = mk_label(card, "FORWARD POWER", &lv_font_montserrat_12, C_MUTED);
    lv_obj_set_pos(fw, 8, 5);
    w.amp_fwd = mk_label(card, "-- W", &lv_font_montserrat_28, C_TEXT);
    lv_obj_set_pos(w.amp_fwd, 8, 17);
    w.amp_bar = lv_bar_create(card);
    lv_obj_set_pos(w.amp_bar, 8, 56);
    lv_obj_set_size(w.amp_bar, 174, 10);
    lv_bar_set_range(w.amp_bar, 0, 100);
    lv_obj_set_style_bg_color(w.amp_bar, C_SURF2, 0);
    lv_obj_set_style_bg_color(w.amp_bar, C_ACCENT2, LV_PART_INDICATOR);
    w.amp_ref = mk_label(card, "REF --", &lv_font_montserrat_12, C_TEXT);
    lv_obj_set_pos(w.amp_ref, 8, 74);
    lv_obj_set_width(w.amp_ref, 84);
    w.amp_swr = mk_label(card, "SWR --", &lv_font_montserrat_12, C_TEXT);
    lv_obj_set_pos(w.amp_swr, 100, 74);
    lv_obj_set_width(w.amp_swr, 82);
    w.amp_info = mk_label(card, "", &lv_font_montserrat_12, C_MUTED);
    lv_obj_set_pos(w.amp_info, 8, 94);
    lv_obj_set_width(w.amp_info, 174);
    lv_label_set_long_mode(w.amp_info, LV_LABEL_LONG_DOT);
    w.amp_fault = mk_label(card, "", &lv_font_montserrat_12, C_WARN);
    lv_obj_set_pos(w.amp_fault, 8, 114);
    lv_obj_set_width(w.amp_fault, 174);
    lv_label_set_long_mode(w.amp_fault, LV_LABEL_LONG_DOT);

    static const char *const names[6] = {"POWER", "OPERATE", "TUNE", "ATU", "ANT", "RESET"};
    for (int i = 0; i < 6; i++) {
        int col = i % 3, row = i / 3;
        lv_obj_t *b = mk_btn(scr, nullptr, amp_btn_cb, (void *)(intptr_t)i, i == 2 ? BTN_ACCENT : BTN_NORMAL, 138, 36);
        lv_obj_set_pos(b, 200 + col * 144, 40 + row * 44);
        w.amp_btn[i] = b;
        w.amp_btn_lbl[i] = mk_label(b, names[i], &lv_font_montserrat_12, C_TEXT);
        lv_obj_set_width(w.amp_btn_lbl[i], 130);
        lv_obj_set_style_text_align(w.amp_btn_lbl[i], LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_center(w.amp_btn_lbl[i]);
        add_off_style(b, w.amp_btn_lbl[i]);
    }
    static const char *const extra_names[4] = {"TUNE CANCEL", "BAND -", "BAND +", "INPUT"};
    for (int i = 0; i < 4; i++) {
        lv_obj_t *b = mk_btn(scr, nullptr, amp_btn_cb, (void *)(intptr_t)(6 + i), BTN_NORMAL, 102, 30);
        lv_obj_set_pos(b, 200 + i * 108, 132);
        w.amp_extra[i] = b;
        w.amp_extra_lbl[i] = mk_label(b, extra_names[i], &lv_font_montserrat_12, C_TEXT);
        lv_obj_set_width(w.amp_extra_lbl[i], 96);
        lv_obj_set_style_text_align(w.amp_extra_lbl[i], LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_center(w.amp_extra_lbl[i]);
        add_off_style(b, w.amp_extra_lbl[i]);
    }
    amp_update();
    go(scr);
}

static void amp_update()
{
    rsp::AmpState a;
    snap_amp(a);
    if (!a.present) {
        set_text(w.amp_title, "Amplifier");
        set_text(w.amp_status, "Not set up at station");
        lv_obj_set_style_bg_color(w.amp_led, lv_color_hex(0x3A4150), 0);
        set_text(w.amp_fwd, "-- W");
        set_text(w.amp_ref, "REF --");
        set_text(w.amp_swr, "SWR --");
        set_text(w.amp_info, "Set up one amplifier in the station panel.");
        set_text(w.amp_fault, "");
        lv_bar_set_value(w.amp_bar, 0, LV_ANIM_OFF);
        for (int i = 0; i < 6; i++) set_off(w.amp_btn[i], w.amp_btn_lbl[i], true);
        for (int i = 0; i < 4; i++) set_off(w.amp_extra[i], w.amp_extra_lbl[i], true);
        return;
    }
    bool kpa = strcmp(a.kind, "kpa1500") == 0;
    bool spe = strcmp(a.kind, "spe2kfa") == 0;
    // The 2K-FA has no station power control: hide POWER and group its buttons.
    set_hidden(w.amp_btn[0], spe);
    if (spe) {
        lv_obj_set_pos(w.amp_btn[1], 200, 40);
        lv_obj_set_pos(w.amp_btn[2], 344, 40);
        lv_obj_set_pos(w.amp_btn[4], 488, 40);
        lv_obj_set_pos(w.amp_btn[3], 200, 84);
        lv_obj_set_pos(w.amp_btn[5], 344, 84);
    } else {
        for (int i = 0; i < 6; i++) lv_obj_set_pos(w.amp_btn[i], 200 + (i % 3) * 144, 40 + (i / 3) * 44);
    }
    set_hidden(w.amp_extra[0], !kpa);
    for (int i = 1; i < 4; i++) set_hidden(w.amp_extra[i], !spe);

    // A 2K-FA that is off (or not answering) cannot be used: grey out everything.
    if (spe && (!a.online || !a.power)) {
        set_text(w.amp_title, a.name);
        set_text(w.amp_status, "Unavailable");
        lv_obj_set_style_bg_color(w.amp_led, a.online ? C_MUTED : C_DANGER, 0);
        set_text(w.amp_fwd, "-- W");
        set_text(w.amp_ref, "REF --");
        set_text(w.amp_swr, "SWR --");
        lv_bar_set_value(w.amp_bar, 0, LV_ANIM_OFF);
        set_text(w.amp_info, a.online ? "Amplifier is off" : "No reply from amplifier");
        set_text(w.amp_fault, a.fault[0] ? a.fault : a.error);
        set_text(w.amp_btn_lbl[1], "OPERATE");
        set_text(w.amp_btn_lbl[2], "TUNE");
        set_text(w.amp_btn_lbl[3], "ATU");
        set_text(w.amp_btn_lbl[4], "ANT");
        set_text(w.amp_btn_lbl[5], "RESET");
        for (int i = 0; i < 6; i++) set_off(w.amp_btn[i], w.amp_btn_lbl[i], true);
        for (int i = 0; i < 4; i++) set_off(w.amp_extra[i], w.amp_extra_lbl[i], true);
        return;
    }
    set_text(w.amp_title, a.name);
    set_text(w.amp_status, a.online ? (a.state[0] ? a.state : (a.power ? "ON" : "OFF")) : "Offline");
    lv_color_t led = !a.online ? C_DANGER : a.operate ? C_OK : a.power ? C_WARN : C_MUTED;
    lv_obj_set_style_bg_color(w.amp_led, led, 0);
    char b[96];
    if (a.online) snprintf(b, sizeof(b), "%d W", (int)lroundf(a.fwd_w));
    else snprintf(b, sizeof(b), "-- W");
    set_text(w.amp_fwd, b);
    int pct = a.online && a.max_w > 1.0f ? (int)lroundf(a.fwd_w / a.max_w * 100.0f) : 0;
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    lv_bar_set_value(w.amp_bar, pct, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(w.amp_bar, pct > 85 ? C_DANGER : pct > 65 ? C_WARN : C_ACCENT2, LV_PART_INDICATOR);
    if (a.online) {
        snprintf(b, sizeof(b), "REF %d W", (int)lroundf(a.ref_w));
        set_text(w.amp_ref, b);
        snprintf(b, sizeof(b), "SWR %.1f", (double)a.swr);
        set_text(w.amp_swr, b);
    } else {
        set_text(w.amp_ref, "REF --");
        set_text(w.amp_swr, "SWR --");
    }
    char info[96];
    snprintf(info, sizeof(info), "%s%sANT %d  |  ATU %s", a.band[0] ? a.band : "Band --", a.band[0] ? "  |  " : "",
             a.antenna, a.atu ? "IN" : "OUT");
    set_text(w.amp_info, info);
    set_text(w.amp_fault, a.fault[0] ? a.fault : a.error);
    set_text(w.amp_btn_lbl[0], a.power ? "POWER OFF" : "POWER ON");
    set_text(w.amp_btn_lbl[1], a.operate ? "STANDBY" : "OPERATE");
    set_text(w.amp_btn_lbl[2], a.tuning ? "TUNING" : "TUNE");
    set_text(w.amp_btn_lbl[3], kpa ? (a.atu ? "ATU IN" : "ATU OUT") : "ATU");
    set_text(w.amp_btn_lbl[4], a.kind[0] == 'a' ? "ANT" : (kpa ? (a.antenna == 1 ? "ANT 1" : "ANT 2") : "ANT"));
    set_text(w.amp_btn_lbl[5], "RESET");
    bool on = a.online && a.power;
    set_off(w.amp_btn[0], w.amp_btn_lbl[0], !a.online || spe);
    set_off(w.amp_btn[1], w.amp_btn_lbl[1], !on || (strcmp(a.kind, "alpha87a") == 0 && strcmp(a.state, "WARMUP") == 0));
    set_off(w.amp_btn[2], w.amp_btn_lbl[2], !on || !a.operate || !(kpa || spe));
    set_off(w.amp_btn[3], w.amp_btn_lbl[3], !on || !kpa);
    set_off(w.amp_btn[4], w.amp_btn_lbl[4], !on || strcmp(a.kind, "alpha87a") == 0);
    set_off(w.amp_btn[5], w.amp_btn_lbl[5], !on || spe);
    set_off(w.amp_extra[0], w.amp_extra_lbl[0], !on || !a.tuning);
    for (int i = 1; i < 4; i++) set_off(w.amp_extra[i], w.amp_extra_lbl[i], !on);
}

// ---------------------------------------------------------------- AC OUTLETS (portrait)
static uint32_t s_pwr_shown = 0xFFFFFFFFu;
static bool s_pwr_was_present = false;

static void pwr_btn_cb(lv_event_t *e)
{
    lv_obj_t *b = lv_event_get_target(e);
    int id = (int)(intptr_t)lv_obj_get_user_data(b);
    static const char *const acts[3] = {"on", "off", "cycle"};
    int act = (int)(intptr_t)lv_event_get_user_data(e);
    if (act >= 0 && act < 3) rsp::power_outlet(id, acts[act]);
}

static void power_rebuild(const rsp::PowerState &ps)
{
    lv_obj_clean(w.pwr_list);
    if (ps.n == 0) {
        lv_obj_t *l = mk_label(w.pwr_list, ps.online ? "No switched outlets" : "No outlet data", &lv_font_montserrat_12, C_MUTED);
        lv_obj_set_width(l, LV_PCT(100));
        lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
        return;
    }
    for (int i = 0; i < ps.n; i++) {
        const rsp::PowerOutlet &o = ps.outlets[i];
        lv_obj_t *row = lv_obj_create(w.pwr_list);
        lv_obj_remove_style_all(row);
        lv_obj_add_style(row, &st_card, 0);
        lv_obj_set_style_pad_all(row, 7, 0);
        lv_obj_set_style_pad_row(row, 4, 0);
        lv_obj_set_size(row, LV_PCT(100), o.switchable ? 74 : 44);
        lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_COLUMN);
        lv_obj_t *top = mk_box(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_height(top, 20);
        lv_obj_set_flex_align(top, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(top, 6, 0);
        lv_obj_t *dot = lv_obj_create(top);
        lv_obj_remove_style_all(dot);
        lv_obj_set_size(dot, 9, 9);
        lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(dot, o.on ? C_OK : lv_color_hex(0x3A4150), 0);
        lv_obj_t *nm = mk_label(top, o.name[0] ? o.name : "Outlet", &lv_font_montserrat_12, C_TEXT);
        lv_obj_set_flex_grow(nm, 1);
        lv_obj_set_height(nm, 16);
        lv_label_set_long_mode(nm, LV_LABEL_LONG_DOT);
        mk_label(top, !o.switchable ? "ALWAYS ON" : (o.on ? "ON" : "OFF"), &lv_font_montserrat_12,
                 !o.switchable ? C_MUTED : (o.on ? C_OK : C_MUTED));
        if (o.switchable) {
            lv_obj_t *br = mk_box(row, LV_FLEX_FLOW_ROW);
            lv_obj_set_height(br, 30);
            lv_obj_set_flex_align(br, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
            static const char *const lbl[3] = {"ON", "OFF", "CYCLE"};
            for (int k = 0; k < 3; k++) {
                lv_obj_t *b = mk_btn(br, lbl[k], pwr_btn_cb, (void *)(intptr_t)k, k == 2 ? BTN_ACCENT : BTN_NORMAL,
                                     k == 2 ? 58 : 42, 28);
                lv_obj_set_style_text_font(b, &lv_font_montserrat_12, 0);
                lv_obj_set_user_data(b, (void *)(intptr_t)o.id);
                if (k == 0) set_disabled(b, o.on || !ps.online);
                if (k == 1) set_disabled(b, !o.on || !ps.online);
                if (k == 2) set_disabled(b, !ps.online);
            }
        }
    }
}

static void power_back_cb(lv_event_t *)
{
    if (!s_power_from_pick) {
        show(SCR_SETTINGS);
        return;
    }
    s_power_from_pick = false;
    k4::State ks;
    snap_k4(ks);
    if (ks.status == k4::Status::ONLINE) {
        s_pick_return = SCR_STARTUP;
        show(SCR_RADIO);
        return;
    }
    // Ask the station to check the radios again. pick_refresh opens one that answers, or
    // stays on the select radio page with "No radio available".
    s_power_check = true;
    rsp::refresh_radios();
    show(SCR_PICK);
}

static void build_power()
{
    lv_obj_t *scr = mk_screen();
    lv_obj_set_style_pad_row(scr, 6, 0);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    mk_header(scr, "Power", power_back_cb);
    w.pwr_status = mk_label(scr, "Waiting for LPC9", &lv_font_montserrat_12, C_MUTED);
    lv_obj_set_width(w.pwr_status, LV_PCT(100));
    lv_label_set_long_mode(w.pwr_status, LV_LABEL_LONG_DOT);
    w.pwr_list = lv_obj_create(scr);
    lv_obj_remove_style_all(w.pwr_list);
    lv_obj_set_width(w.pwr_list, LV_PCT(100));
    lv_obj_set_height(w.pwr_list, 520);
    lv_obj_set_flex_flow(w.pwr_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(w.pwr_list, 6, 0);
    lv_obj_set_scroll_dir(w.pwr_list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(w.pwr_list, LV_SCROLLBAR_MODE_OFF);
    s_pwr_shown = 0xFFFFFFFFu;
    power_update();
    go(scr);
}

static void power_update()
{
    rsp::PowerState ps;
    snap_power(ps);
    if (!ps.present) {
        set_text(w.pwr_status, "LPC9 not set up at the station");
        lv_obj_set_style_text_color(w.pwr_status, C_MUTED, 0);
    } else if (!ps.online) {
        char b[80];
        snprintf(b, sizeof(b), "LPC9 offline%s%s", ps.error[0] ? ": " : "", ps.error);
        set_text(w.pwr_status, b);
        lv_obj_set_style_text_color(w.pwr_status, C_WARN, 0);
    } else {
        set_text(w.pwr_status, "LPC9 online  |  8 switched outlets");
        lv_obj_set_style_text_color(w.pwr_status, C_OK, 0);
    }
    if (w.pwr_list && (ps.seq != s_pwr_shown || ps.present != s_pwr_was_present)) {
        s_pwr_shown = ps.seq;
        s_pwr_was_present = ps.present;
        power_rebuild(ps);
    }
}

// ---------------------------------------------------------------- periodic update
static void wifi_status_text(char *buf, size_t n)
{
    const Settings &st = store_settings();
    if (wifi_mgr_connected()) snprintf(buf, n, "%s  %d dBm", st.wifi_ssid, wifi_mgr_rssi());
    else if (!st.wifi_ssid[0]) snprintf(buf, n, "Tap to set up Wi-Fi");
    else snprintf(buf, n, "Connecting to %s", st.wifi_ssid);
}

// Portrait pages turn with the stick (accelerometer), with a little hysteresis.
// The long axis is the IMU's X axis (measured): about -0.8 g with the USB end up, +0.9 g with it down.
static void orient_check()
{
    static uint32_t s_last = 0, s_since = 0;
    static int s_want = -1;
    uint32_t now = lv_tick_get();
    if (!store_auto_orient() || display_is_landscape() || now - s_last < 250) return;
    s_last = now;
    float ax, ay, az;
    if (!imu_read(&ax, &ay, &az)) return;
    static uint32_t s_log = 0;
    if (now - s_log > 2000 && fabsf(az) < 0.7f) { // held up, not lying flat
        s_log = now;
        ESP_LOGI("ui", "orientation: x %+.2f y %+.2f z %+.2f g", ax, ay, az);
    }
    int want = ax < -0.45f ? 1 : ax > 0.45f ? 0 : -1; // flip = USB up; flat or sideways: leave it
    if (want < 0) return;
    if (want != s_want) {
        s_want = want;
        s_since = now;
        return;
    }
    if (now - s_since < 600) return; // held that way for a moment
    if ((store_settings().flip != 0) != (want == 1)) {
        store_settings_mut().flip = want;
        display_set_flip(want == 1);
    }
}

static volatile bool s_home_req = false;
void ui_home() { s_home_req = true; }

static void ui_timer_cb(lv_timer_t *)
{
    // Keep sampling on every screen so the charging voltage history stays time-accurate.
    if (!s_gallery) battery_get();
    if (s_home_req) { // the stick was paired: Connect is on the startup page
        s_home_req = false;
        if (s_cur == SCR_RADIO || s_cur == SCR_SPECTRUM || s_cur == SCR_PICK || s_cur == SCR_FT8 ||
            s_cur == SCR_FT8DEF || s_cur == SCR_ROTOR || s_cur == SCR_AMP || s_cur == SCR_POWER)
            show(SCR_STARTUP);
        else if (s_cur == SCR_SETTINGS)
            s_settings_return = SCR_STARTUP;
        else if (s_cur == SCR_WIFI)
            s_wifi_return = SCR_STARTUP;
    }
    orient_check();
    connect_watch();
    audio_path_watch();
    boot_ready_watch();
    char b[80];
    switch (s_cur) {
    case SCR_HOME:
        wifi_status_text(b, sizeof(b));
        set_text(w.wifi_chip_lbl, b);
        lv_obj_set_style_bg_color(w.wifi_chip_dot,
                                  wifi_mgr_connected() ? C_OK : (store_settings().wifi_ssid[0] ? C_WARN : C_MUTED), 0);
        break;
    case SCR_SESSION: {
        snap_mumble(s_snap, false);
        if (s_snap.list_version != s_list_shown) snap_mumble(s_snap, true);
        session_update();
        break;
    }
    case SCR_SETTINGS:
        wifi_status_text(b, sizeof(b));
        set_text(w.set_wifi_lbl, b);
        snprintf(b, sizeof(b), "IP %s", wifi_mgr_ip());
        set_text(w.set_ip_lbl, b);
        {
            bool opus = store_radio_audio();
            set_checked(w.set_aud_opus, opus);
            set_checked(w.set_aud_mumble, !opus);
        }
        {
            int ml = audio_mic_level();
            lv_bar_set_value(w.set_mic_bar, ml, LV_ANIM_OFF);
            // the top of the scale (above about -6 dBFS) is red: too hot
            lv_obj_set_style_bg_color(w.set_mic_bar, ml > 88 ? C_DANGER : ml > 75 ? C_WARN : C_OK, LV_PART_INDICATOR);
            lv_bar_set_value(w.set_rx_bar, audio_out_level(), LV_ANIM_OFF);
        }
        break;
    case SCR_RADIO:
        snap_mumble(s_snap, false);
        radio_update();
        if (s_ft8_pending && s_k4.op_mode) {
            s_ft8_pending = false;
            show(SCR_FT8);
        }
        break;
    case SCR_FT8: ft8_update(); break;
    case SCR_FT8DEF: break; // static while it is open
    case SCR_SPECTRUM: break; // has its own fast timer
    case SCR_STARTUP: startup_update(); break;
    case SCR_PICK: pick_refresh(); break;
    case SCR_ROTOR: rotator_update(); break;
    case SCR_AMP: amp_update(); break;
    case SCR_POWER: power_update(); break;
    case SCR_WIFI:
        wifi_status_text(b, sizeof(b));
        set_text(w.wifi_status, b);
        if (s_scan_n != s_scan_shown) {
            s_scan_shown = s_scan_n;
            wifi_rebuild_list();
        }
        break;
    default: break;
    }
}

// Push-to-talk sources: on-screen button and the BOOT key (polled fast).
static void ptt_timer_cb(lv_timer_t *)
{
    static bool boot_prev = false;
    // The screen can be dark to save battery (the web page asks for it). The PTT key brings it
    // back, and that press does not key the radio.
    if (display_is_blank()) {
        bool key = board_boot_button_pressed();
        if (key) display_set_blank(false);
        boot_prev = key;
        s_ui_ptt = false;
        mumble_app_set_ptt(false);
        k4::set_ptt(false);
        return;
    }
    // The BOOT key keys the radio only on the two pages that show a transmit control.
    bool page_tx = s_cur == SCR_SESSION || s_cur == SCR_RADIO;
    bool boot = page_tx && board_boot_button_pressed();
    if (!page_tx) boot_prev = false;
    bool ptt;
    if (store_settings().latch_ptt) {
        if (boot && !boot_prev) s_ui_ptt = !s_ui_ptt;
        ptt = s_ui_ptt;
    } else {
        ptt = s_ui_ptt || boot;
    }
    // The radio page PTT follows the selected audio path (Mumble or station/K4); the Mumble
    // session page keys only Mumble and never the station radio.
    mumble_app_set_ptt(ptt);
    k4::set_ptt(s_cur == SCR_SESSION ? false : ptt);
    boot_prev = boot;
}

// ---------------------------------------------------------------- documentation gallery
static void gallery_clear()
{
    s_g_k4 = k4::State();
    s_g_mumble = UiSnapshot();
    s_g_ft8 = rsp::Ft8State();
    s_g_radios = rsp::RadioList();
    s_g_rot = rsp::RotatorList();
    s_g_amp = rsp::AmpState();
    s_g_power = rsp::PowerState();
    s_g_batt = BatteryState();
    s_rit_state = RIT_OFF;
    s_rit_synced = false;
}

static void gallery_servers()
{
    // Sample servers only: the gallery must never show a real host, user or password.
    ServerCfg &a = s_g_servers[0];
    ServerCfg &b = s_g_servers[1];
    memset(&a, 0, sizeof(a));
    memset(&b, 0, sizeof(b));
    strlcpy(a.name, "W1VE", sizeof(a.name));
    strlcpy(a.host, "mumble.example.com", sizeof(a.host));
    a.port = 64738;
    strlcpy(a.user, "RemoteStick", sizeof(a.user));
    strlcpy(a.pass, "example", sizeof(a.pass));
    strlcpy(b.name, "Field Day", sizeof(b.name));
    strlcpy(b.host, "fieldday.example.net", sizeof(b.host));
    b.port = 64738;
    strlcpy(b.user, "RemoteStick", sizeof(b.user));
    strlcpy(b.channel, "Ops", sizeof(b.channel));
}

static void gallery_radio(bool cw, bool ft8)
{
    k4::State &st = s_g_k4;
    st.status = k4::Status::ONLINE;
    st.relay = true;
    st.direct = false;
    st.radio = "Icom IC-7610";
    st.freq[0] = ft8 ? 14074000ULL : 14250000ULL;
    st.freq[1] = 14265000ULL;
    st.have_freq[0] = st.have_freq[1] = true;
    st.mode[0] = ft8 ? 2 : (cw ? 3 : 2);
    st.mode[1] = 2;
    strlcpy(st.mode_lbl[0], ft8 ? "USB" : (cw ? "CW" : "USB"), sizeof(st.mode_lbl[0]));
    strlcpy(st.mode_lbl[1], "USB", sizeof(st.mode_lbl[1]));
    strlcpy(st.slot_lbl[0], "Main", sizeof(st.slot_lbl[0]));
    strlcpy(st.slot_lbl[1], "Sub", sizeof(st.slot_lbl[1]));
    st.have_step[0] = st.have_step[1] = true;
    st.step[0] = st.step[1] = 2;
    st.band[0] = 5; // 20 m
    st.band[1] = 5;
    st.smeter[0] = 18;
    st.smeter[1] = 8;
    st.sm_frac = 18.0f / 42.0f;
    strlcpy(st.sm_text, "S7", sizeof(st.sm_text));
    st.span[0] = 25000;
    st.span[1] = 25000;
    st.bw[0] = cw ? 500 : 2700;
    st.bw[1] = 2700;
    st.split = false;
    st.tx = false;
    st.cw_busy = false;
    st.speed = cw ? 24 : 22;
    st.sel = 0;
    st.receivers = 2;
    st.cw_min = 6;
    st.cw_max = 48;
    st.has_audio = true;
    st.has_scope = true;
    st.scope_note = false;
    st.op_mode = ft8 ? 1 : 0;
    if (cw) {
        st.rit_on[0] = true;
        st.rit_hz[0] = 120;
    }
}

static void gallery_mumble()
{
    UiSnapshot &m = s_g_mumble;
    m.conn = AppConn::CONNECTED;
    m.server_name = s_g_servers[0].name[0] ? s_g_servers[0].name : "Station Mumble";
    m.channel_name = "Main";
    m.channel_id = 12;
    m.ping_ms = 38;
    m.udp = true;
    m.self_mute = false;
    m.self_deaf = false;
    m.rx_active = true;
    m.talker = "K1ABC";
    m.list_version = 1;
    UiChannel c1;
    c1.id = 12;
    c1.parent = 0;
    c1.depth = 0;
    c1.name = "Main";
    c1.users = 4;
    UiChannel c2;
    c2.id = 13;
    c2.parent = 12;
    c2.depth = 1;
    c2.name = "Ops";
    c2.users = 2;
    UiChannel c3;
    c3.id = 14;
    c3.parent = 12;
    c3.depth = 1;
    c3.name = "Antenna";
    c3.users = 1;
    m.channels = {c1, c2, c3};
    UiUser u1;
    u1.session = 101;
    u1.name = "W1VE";
    u1.muted = false;
    u1.deaf = false;
    u1.talking = false;
    u1.me = true;
    UiUser u2;
    u2.session = 102;
    u2.name = "K1ABC";
    u2.muted = false;
    u2.deaf = false;
    u2.talking = true;
    u2.me = false;
    UiUser u3;
    u3.session = 103;
    u3.name = "N2XYZ";
    u3.muted = true;
    u3.deaf = false;
    u3.talking = false;
    u3.me = false;
    UiUser u4;
    u4.session = 104;
    u4.name = "G4ABC";
    u4.muted = false;
    u4.deaf = true;
    u4.talking = false;
    u4.me = false;
    m.users = {u1, u2, u3, u4};
}

static void gallery_radio_list()
{
    rsp::RadioList &rl = s_g_radios;
    rl = rsp::RadioList();
    rl.n = 3;
    strlcpy(rl.active, "Main Rig", sizeof(rl.active));
    strlcpy(rl.radios[0].name, "Main Rig", sizeof(rl.radios[0].name));
    strlcpy(rl.radios[0].model, "Icom IC-7610", sizeof(rl.radios[0].model));
    strlcpy(rl.radios[0].address, "COM7  115200", sizeof(rl.radios[0].address));
    rl.radios[0].available = true;
    strlcpy(rl.radios[1].name, "Dummy", sizeof(rl.radios[1].name));
    strlcpy(rl.radios[1].model, "Kenwood TS-590SG (dummy)", sizeof(rl.radios[1].model));
    strlcpy(rl.radios[1].address, "simulated", sizeof(rl.radios[1].address));
    rl.radios[1].available = true;
    strlcpy(rl.radios[2].name, "Field K4", sizeof(rl.radios[2].name));
    strlcpy(rl.radios[2].model, "Elecraft K4", sizeof(rl.radios[2].model));
    strlcpy(rl.radios[2].address, "192.168.1.50", sizeof(rl.radios[2].address));
    rl.radios[2].available = false;
    strlcpy(rl.radios[2].detail, "cannot reach 192.168.1.50:9205 (radio off or unplugged?)", sizeof(rl.radios[2].detail));
    rl.seq = 1;
}

static void gallery_ft8_state()
{
    rsp::Ft8State &f = s_g_ft8;
    f.supported = true;
    f.active = true;
    f.mode = 1;
    f.even = true;
    f.tx_enabled = true;
    f.tx_now = false;
    f.clock_ok = true;
    f.slot_ms_left = 11000;
    f.log_count = 37;
    strlcpy(f.slot, "2026-12-16T15:42:15", sizeof(f.slot));
    strlcpy(f.tx_text, "K1ABC W1VE R-05", sizeof(f.tx_text));
    strlcpy(f.qso_call, "K1ABC", sizeof(f.qso_call));
    strlcpy(f.qso_stage, "R-05", sizeof(f.qso_stage));
    f.qso_tries = 2;
    strlcpy(f.grid, "FN54", sizeof(f.grid));
    f.tx_hz = 1500;
    f.retries = 5;
    f.auto_log = true;
    f.has_defaults = true;
    f.note[0] = 0;
    f.nbands = 4;
    const char *names[4] = {"20m", "40m", "15m", "10m"};
    const uint64_t ft8[4] = {14074000, 7074000, 21074000, 28074000};
    const uint64_t ft4[4] = {14080000, 7047000, 21140000, 28180000};
    for (int i = 0; i < 4; i++) {
        strlcpy(f.bands[i].id, names[i], sizeof(f.bands[i].id));
        f.bands[i].ft8 = ft8[i];
        f.bands[i].ft4 = ft4[i];
    }
    f.nmsg = 5;
    auto msg = [&](int i, const char *text, const char *call, const char *grid, int snr, int hz, bool cq) {
        strlcpy(f.msg[i].text, text, sizeof(f.msg[i].text));
        strlcpy(f.msg[i].call, call, sizeof(f.msg[i].call));
        strlcpy(f.msg[i].grid, grid, sizeof(f.msg[i].grid));
        f.msg[i].snr = snr;
        f.msg[i].hz = hz;
        f.msg[i].cq = cq;
    };
    msg(0, "CQ K1ABC FN44", "K1ABC", "FN44", -6, 1310, true);
    msg(1, "W1VE K1ABC -12", "K1ABC", "FN44", -12, 1310, false);
    msg(2, "K1ABC W1VE R-05", "K1ABC", "FN44", -9, 1310, false);
    msg(3, "CQ N2XYZ FN31", "N2XYZ", "FN31", -15, 1680, true);
    msg(4, "W2ABC K1ABC 73", "W2ABC", "FN20", -9, 2040, false);
    f.decode_seq = 1;
    f.tx_text[0] = 0;
    strlcpy(f.tx_text, "K1ABC W1VE R-05", sizeof(f.tx_text));
}

static void gallery_rotator_state()
{
    rsp::RotatorList &rl = s_g_rot;
    rl = rsp::RotatorList();
    rl.n = 3;
    rl.has_loc = true;
    rl.lat = 44.0f;
    rl.lon = -69.0f;
    rl.npresets = 6;
    const float az[6] = {60, 160, 200, 90, 20, 300};
    const char *pn[6] = {"Europe", "S. America", "Caribbean", "Africa", "Asia", "VK / ZL"};
    for (int i = 0; i < 6; i++) {
        rl.preset_az[i] = az[i];
        strlcpy(rl.preset_name[i], pn[i], sizeof(rl.preset_name[i]));
    }
    strlcpy(s_rot_deg, "90", sizeof(s_rot_deg));
    const char *ids[3] = {"rot1", "rot2", "rot3"};
    const char *names[3] = {"Rot 1", "Rot 2", "Rot 3"};
    const float cur[3] = {45.0f, 135.0f, 250.0f};
    const bool tgt[3] = {true, false, true};
    const float target[3] = {60.0f, 0.0f, 300.0f};
    for (int i = 0; i < 3; i++) {
        strlcpy(rl.rot[i].id, ids[i], sizeof(rl.rot[i].id));
        strlcpy(rl.rot[i].name, names[i], sizeof(rl.rot[i].name));
        rl.rot[i].online = true;
        rl.rot[i].has_az = true;
        rl.rot[i].az = cur[i];
        rl.rot[i].has_target = tgt[i];
        rl.rot[i].target = target[i];
    }
    rl.seq = 7;
}

static void gallery_amp_state()
{
    rsp::AmpState &a = s_g_amp;
    a = rsp::AmpState();
    a.present = true;
    a.online = true;
    strlcpy(a.kind, "spe2kfa", sizeof(a.kind));
    strlcpy(a.name, "SPE 2K-FA", sizeof(a.name));
    strlcpy(a.state, "OPERATE", sizeof(a.state));
    strlcpy(a.band, "20m", sizeof(a.band));
    a.power = true;
    a.operate = true;
    a.atu = true;
    a.tuning = false;
    a.fwd_w = 850.0f;
    a.ref_w = 6.0f;
    a.swr = 1.2f;
    a.max_w = 2000.0f;
    a.antenna = 1;
}

static void gallery_power_state()
{
    rsp::PowerState &ps = s_g_power;
    ps = rsp::PowerState();
    ps.present = true;
    ps.online = true;
    ps.n = 10;
    const char *names[10] = {"Radio", "Amplifier", "Rotator", "Computer", "Monitor",
                             "Lights", "Spare 1", "Spare 2", "UPS", "Router"};
    const bool on[10] = {true, true, true, false, true, false, false, true, true, true};
    for (int i = 0; i < 10; i++) {
        ps.outlets[i].id = i + 1;
        strlcpy(ps.outlets[i].name, names[i], sizeof(ps.outlets[i].name));
        ps.outlets[i].on = on[i];
        ps.outlets[i].switchable = i < 8;
    }
    ps.seq = 3;
}

static void gallery_pan(k4::PanFrame &pf, int pass)
{
    pf.seq = (uint32_t)(pass + 1);
    pf.center_hz = 14250000;
    pf.tier_khz = 25;
    pf.nbins = 512;
    for (int i = 0; i < 512; i++) {
        float fk = ((float)i + 0.5f) * 25.0f / 512.0f - 12.5f; // kHz from the centre
        float v = 80.0f + 4.0f * sinf((float)i * 0.31f) + 3.0f * sinf((float)i * 0.093f + (float)pass * 0.7f) +
                  (float)((i * 37 + pass * 13) % 5 - 2);
        float sig = 0;
        sig += 55.0f * expf(-powf((fk - 2.4f) / 0.95f, 2.0f)); // SSB signal
        sig += 26.0f * expf(-powf((fk - 1.7f) / 0.20f, 2.0f));
        sig += 22.0f * expf(-powf((fk + 6.9f) / 0.35f, 2.0f)); // CW signal
        sig += 18.0f * expf(-powf((fk + 6.9f) / 0.08f, 2.0f));
        sig += 14.0f * expf(-powf((fk + 9.4f) / 0.60f, 2.0f));
        sig += 17.0f * expf(-powf((fk - 9.7f) / 1.10f, 2.0f));
        sig *= 0.82f + 0.18f * sinf((float)pass * 0.9f + (float)i * 0.13f);
        int b = (int)(v + sig);
        if (b < 0) b = 0;
        if (b > 255) b = 255;
        pf.bins[i] = (uint8_t)b;
    }
}

bool ui_gallery_show(const char *name)
{
    if (!name || !name[0]) return false;
    gallery_clear();
    gallery_servers();
    s_gallery = true;
    s_instant = true;

    if (!strcmp(name, "startup")) {
        gallery_radio(false, false);
        gallery_mumble();
        s_g_batt.present = true;
        s_g_batt.charging = true;
        s_g_batt.percent = 82;
        show(SCR_STARTUP);
        startup_update();
        // Sample station and Wi-Fi values; never the live setup.
        set_text(w.st_wifi_l1, "Home Wi-Fi");
        set_text(w.st_wifi_l2, "IP 192.168.88.210\nSignal -54 dBm");
        set_hidden(w.st_wifi_l2, false);
        lv_obj_set_style_text_color(w.st_wifi_dot, C_OK, 0);
        set_text(w.st_name, "W1VE Station");
        set_text(w.st_k4_ip, "Icom IC-7610 through the relay\nAudio: from the station");
        set_text(w.st_url, "Setup: http://192.168.88.210");
        set_hidden(w.st_setup_card, true);
        set_hidden(w.st_wifi_btn, true);
        set_hidden(w.st_name, false);
        set_hidden(w.st_k4_ip, false);
        set_hidden(w.st_k4_btn, false);
        set_hidden(w.st_url, false);
        set_disabled(w.st_k4_btn, false);
    } else if (!strcmp(name, "radio_ssb") || !strcmp(name, "radio_cw")) {
        bool cw = !strcmp(name, "radio_cw");
        gallery_radio(cw, false);
        gallery_mumble();
        show(SCR_RADIO);
        snap_mumble(s_snap, false);
        radio_update();
    } else if (!strcmp(name, "spectrum")) {
        gallery_radio(false, false);
        gallery_mumble();
        show(SCR_SPECTRUM);
        for (int i = 0; i < 50; i++) {
            k4::PanFrame pf;
            gallery_pan(pf, i);
            sp_render(pf);
        }
        sp_header_update();
    } else if (!strcmp(name, "pick")) {
        gallery_radio_list();
        gallery_power_state();
        s_g_k4.status = k4::Status::CONNECTING;
        s_g_k4.relay = true;
        s_g_k4.radio = "Icom IC-7610";
        show(SCR_PICK);
        pick_refresh();
    } else if (!strcmp(name, "ft8")) {
        gallery_radio(false, true);
        gallery_mumble();
        gallery_ft8_state();
        s_ft8_txlog_n = 4;
        const char *log[4] = {"> CQ W1VE FN54", "> K1ABC W1VE -05", "> K1ABC W1VE R-04", "> K1ABC W1VE R-05"};
        for (int i = 0; i < 4; i++) strlcpy(s_ft8_txlog[i], log[i], sizeof(s_ft8_txlog[i]));
        s_ft8_last_tx[0] = 0;
        s_ft8_qso_last[0] = 0;
        strlcpy(s_ft8_last_tx, s_g_ft8.tx_text, sizeof(s_ft8_last_tx));
        strlcpy(s_ft8_qso_last, s_g_ft8.qso_call, sizeof(s_ft8_qso_last));
        s_ft8_tx_on = false;
        s_ft8_tx_pending_until = 0;
        s_ft8_band_idx = 0;
        s_ft8_band_hold = 0;
        s_ft8_even = true;
        show(SCR_FT8);
        ft8_update();
    } else if (!strcmp(name, "ft8_defaults")) {
        gallery_radio(false, true);
        gallery_ft8_state();
        s_ft8_def_loaded = false;
        s_ft8_def_need_grid = false;
        s_ft8_def_bad_grid = false;
        show(SCR_FT8DEF);
    } else if (!strcmp(name, "home")) {
        show(SCR_HOME);
        set_text(w.wifi_chip_lbl, "Home Wi-Fi  -54 dBm");
        lv_obj_set_style_bg_color(w.wifi_chip_dot, C_OK, 0);
    } else if (!strcmp(name, "edit_server")) {
        s_edit_idx = 0;
        s_edit = s_g_servers[0];
        s_del_armed = false;
        show(SCR_EDIT);
    } else if (!strcmp(name, "session") || !strcmp(name, "session_channels")) {
        gallery_mumble();
        s_tab_channels = !strcmp(name, "session_channels");
        show(SCR_SESSION);
        snap_mumble(s_snap, true);
        session_update();
    } else if (!strcmp(name, "text")) {
        open_text("Display name", "W1VE-ME", false, false, 23, [](const char *) {});
    } else if (!strcmp(name, "settings") || !strcmp(name, "settings_more")) {
        s_g_k4.status = k4::Status::ONLINE; // live session in the sample: Select Radio is on
        s_g_k4.relay = true;
        show(SCR_SETTINGS);
        set_text(w.set_wifi_lbl, "Home Wi-Fi  -54 dBm");
        set_text(w.set_ip_lbl, "IP 192.168.88.210");
        set_checked(w.set_aud_opus, true);
        set_checked(w.set_aud_mumble, false);
        lv_bar_set_value(w.set_mic_bar, 28, LV_ANIM_OFF);
        lv_bar_set_value(w.set_rx_bar, 44, LV_ANIM_OFF);
        if (!strcmp(name, "settings_more")) {
            lv_obj_update_layout(lv_scr_act());
            lv_obj_scroll_to_y(lv_scr_act(), 2000, LV_ANIM_OFF);
        }
    } else if (!strcmp(name, "wifi")) {
        show(SCR_WIFI);
        s_scan_n = 4;
        strlcpy(s_scan[0].ssid, "Home Wi-Fi", sizeof(s_scan[0].ssid));
        s_scan[0].rssi = -48;
        strlcpy(s_scan[1].ssid, "Club House", sizeof(s_scan[1].ssid));
        s_scan[1].rssi = -61;
        strlcpy(s_scan[2].ssid, "Field Day", sizeof(s_scan[2].ssid));
        s_scan[2].rssi = -73;
        strlcpy(s_scan[3].ssid, "Guest Network", sizeof(s_scan[3].ssid));
        s_scan[3].rssi = -84;
        s_scan_shown = s_scan_n;
        set_text(w.wifi_status, "Home Wi-Fi  -54 dBm");
        wifi_rebuild_list();
    } else if (!strcmp(name, "cw_macros")) {
        show(SCR_RADIOSET);
    } else if (!strcmp(name, "rotator")) {
        gallery_rotator_state();
        show(SCR_ROTOR);
    } else if (!strcmp(name, "amplifier")) {
        gallery_amp_state();
        show(SCR_AMP);
    } else if (!strcmp(name, "ac_outlets") || !strcmp(name, "ac_outlets_more")) {
        gallery_power_state();
        show(SCR_POWER);
        if (!strcmp(name, "ac_outlets_more")) {
            lv_obj_update_layout(lv_scr_act());
            lv_obj_scroll_to_y(w.pwr_list, 2000, LV_ANIM_OFF);
        }
    } else {
        s_gallery = false;
        s_instant = false;
        return false;
    }
    return true;
}

void ui_gallery_end()
{
    if (!s_gallery) return;
    s_gallery = false;
    s_instant = true;
    show(SCR_STARTUP);
    startup_update();
    // Drop sample state that lives outside the scene snapshots, so the live pages
    // do not show fake FT8 logs, Wi-Fi scan results or edit fields after a capture.
    s_tab_channels = false;
    s_edit_idx = -1;
    memset(&s_edit, 0, sizeof(s_edit));
    s_del_armed = false;
    s_scan_n = -1;
    s_scan_shown = -2;
    memset(s_scan, 0, sizeof(s_scan));
    s_ft8_def_loaded = false;
    s_ft8_def_need_grid = false;
    s_ft8_def_bad_grid = false;
    s_ft8_def_grid[0] = 0;
    s_ft8_def_hz = 1500;
    s_ft8_def_retries = 5;
    s_ft8_def_autolog = true;
    s_ft8_last_tx[0] = 0;
    s_ft8_qso_last[0] = 0;
    s_ft8_txlog_n = 0;
    memset(s_ft8_txlog, 0, sizeof(s_ft8_txlog));
    s_ft8_tx_on = false;
    s_ft8_tx_pending_until = 0;
    s_ft8_band_idx = 0;
    s_ft8_band_hold = 0;
    s_ft8_even = true;
    s_ft8_pending = false;
    s_pick_seq = 0xFFFFFFFFu;
    memset(s_pick_name, 0, sizeof(s_pick_name));
    s_power_from_pick = false;
    s_power_check = false;
    s_rot_last_seq = 0xFFFFFFFFu;
    s_rot_sel_id[0] = 0;
    s_rot_deg[0] = 0;
    s_text_done = nullptr;
    s_text_ta = nullptr;
    gallery_clear();
}

void ui_init()
{
    if (!display_lock(-1)) return;
    styles_init();
    lv_disp_t *d = lv_disp_get_default();
    lv_theme_t *th = lv_theme_default_init(d, C_ACCENT, C_ACCENT2, true, &lv_font_montserrat_14);
    lv_disp_set_theme(d, th);
    lv_obj_set_style_bg_color(lv_scr_act(), C_BG, 0);

    // Start on the startup page (logo, Wi-Fi status, Connect).
    // Reconnect the last standalone Mumble server only when no station is set up: a station
    // connects to its own Mumble server (or uses station audio) from Connect.
    int last = store_settings().last_server;
    if (!store_station_ready() && last >= 0 && last < store_server_count() && store_settings().wifi_ssid[0])
        mumble_app_connect(store_server(last));
    show(SCR_STARTUP);
    lv_timer_create(ui_timer_cb, 150, nullptr);
    lv_timer_create(ptt_timer_cb, 30, nullptr);
    display_unlock();
}
