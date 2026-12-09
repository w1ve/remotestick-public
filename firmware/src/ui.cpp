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

static lv_style_t st_card, st_btn, st_btn_pr, st_btn_accent, st_btn_danger, st_chip;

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

// Box with uniform padding (LVGL 8 has no margins) - used to inset sliders.
static lv_obj_t *mk_pad_box(lv_obj_t *p, int pad)
{
    lv_obj_t *o = mk_box(p, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(o, pad, 0);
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

// ---------------------------------------------------------------- state
enum ScreenId {
    SCR_HOME, SCR_SESSION, SCR_EDIT, SCR_TEXT, SCR_SETTINGS, SCR_WIFI, SCR_RADIO, SCR_RADIOSET, SCR_SPECTRUM, SCR_STARTUP
};

static ScreenId s_cur = SCR_HOME;
static ScreenId s_settings_return = SCR_HOME;
static ScreenId s_wifi_return = SCR_RADIO;
static ScreenId s_radioset_return = SCR_SETTINGS;

// widgets of the current screen (reset on every screen build)
struct W {
    lv_obj_t *wifi_chip_lbl, *wifi_chip_dot;
    lv_obj_t *ses_title, *ses_status, *ses_dot, *ses_channel, *ses_list, *ses_talker, *ses_mute, *ses_deaf;
    lv_obj_t *ses_ptt, *ses_ptt_lbl, *ses_ptt_sub, *ses_meter, *ses_tab_users, *ses_tab_ch;
    lv_obj_t *set_wifi_lbl, *set_ip_lbl, *set_mic_bar, *set_k4gain_lbl, *set_rx_bar, *set_mic_lbl[3];
    lv_obj_t *rad_rx_meter, *rad_tx_meters, *rad_rx_cover, *rad_sm_read;
    lv_obj_t *wifi_list, *wifi_spinner, *wifi_status;
    lv_obj_t *edit_del_btn;
    // K4 radio page
    lv_obj_t *rad_status, *rad_dot, *rad_m, *rad_s, *rad_mode, *rad_rit, *rad_card, *rad_digit[10], *rad_rit_lbl;
    lv_obj_t *rad_dial, *rad_dial_dot, *rad_dial_step, *rad_ptt, *rad_ptt_lbl, *rad_cw, *rad_ssb, *rad_macro[6];
    lv_obj_t *rad_speed, *rad_speed_lbl, *rad_tx_lbl, *rad_mumble_btn;
    lv_obj_t *rad_aud_k4, *rad_aud_mb, *rad_aud_k4_lbl, *rad_aud_mb_lbl, *rad_ssb_blk, *rad_cw_blk, *rad_ptt_sub;
    lv_obj_t *rad_band, *rad_band_lbl, *rad_mode_btn, *rad_mode_lbl, *rad_smeter, *rad_sm_cover;
    lv_obj_t *rad_swr_cover, *rad_pwr_cap, *rad_swr_cap;
    lv_obj_t *sp_tx, *sp_tx_lbl, *sp_macros;
    // startup page
    lv_obj_t *st_wifi_card, *st_wifi_l1, *st_wifi_l2, *st_wifi_btn, *st_wifi_dot, *st_k4_btn, *st_k4_lbl, *st_k4_ip;
    lv_obj_t *st_setup_card, *st_setup_lbl, *st_name, *st_url;
    // spectrum (landscape)
    lv_obj_t *sp_canvas, *sp_freq, *sp_mode, *sp_span, *sp_info, *sp_ms, *sp_grid_lbl[8], *sp_noscope;
    lv_obj_t *rad_ptt_icon, *rad_pan, *st_wifi_icon, *st_wifi_ip;
};
static W w;

static UiSnapshot s_snap;
static uint32_t s_list_shown = 0xFFFFFFFF;
static bool s_tab_channels = false;
static bool s_ui_ptt = false;

static void build_home();
static void build_session();
static void build_settings();
static void build_wifi();
static void build_radio();
static void build_radioset();
static void build_spectrum();
static void build_startup();
static void startup_update();
static void open_radio_cb(lv_event_t *);
static void build_edit();

static void show(ScreenId id)
{
    memset(&w, 0, sizeof(w));
    s_list_shown = 0xFFFFFFFF;
    s_cur = id;
    // Leaving a page must not leave the transmitter keyed or a latched PTT on.
    if (s_ui_ptt) {
        s_ui_ptt = false;
        mumble_app_set_ptt(false);
        k4::set_ptt(false);
    }
    // The spectrum is the only landscape screen.
    bool land = id == SCR_SPECTRUM;
    if (land != display_is_landscape()) {
        display_set_landscape(land);
        s_instant = true;
    }
    k4::spectrum_enable(land);
    if (id != SCR_RADIO) k4::smeter_enable(-1); // only polled while the K4 page shows it
    switch (id) {
    case SCR_HOME: build_home(); break;
    case SCR_SESSION: build_session(); break;
    case SCR_SETTINGS: build_settings(); break;
    case SCR_WIFI: build_wifi(); break;
    case SCR_EDIT: build_edit(); break;
    case SCR_RADIO: build_radio(); break;
    case SCR_RADIOSET: build_radioset(); break;
    case SCR_SPECTRUM: build_spectrum(); break;
    case SCR_STARTUP: build_startup(); break;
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
static int s_edit_idx = -1;
static bool s_del_armed = false;

static void home_edit_cb(lv_event_t *e)
{
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    s_edit_idx = idx;
    if (idx >= 0) s_edit = store_server(idx);
    else {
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

    // Header: back to the K4 page | "Mumble servers" | settings
    mk_header(scr, "Mumble", open_radio_cb, LV_SYMBOL_SETTINGS, open_settings_cb);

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

    int n = store_server_count();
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
        lv_obj_t *b = mk_btn(c, LV_SYMBOL_PLUS "  Add server", home_edit_cb, (void *)(intptr_t)-1, BTN_ACCENT);
    }
    for (int i = 0; i < n; i++) {
        const ServerCfg &sv = store_server(i);
        lv_obj_t *c = lv_obj_create(list);
        lv_obj_remove_style_all(c);
        lv_obj_add_style(c, &st_card, 0);
        lv_obj_add_style(c, &st_btn_pr, LV_STATE_PRESSED);
        if (i == store_settings().last_server) lv_obj_set_style_border_color(c, lv_color_hex(0x3D3470), 0);
        lv_obj_set_size(c, LV_PCT(100), 64);
        lv_obj_set_style_pad_all(c, 0, 0);
        lv_obj_set_style_pad_left(c, 12, 0);
        lv_obj_clear_flag(c, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(c, home_connect_cb, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)i);
        lv_obj_add_event_cb(c, home_edit_cb, LV_EVENT_LONG_PRESSED, (void *)(intptr_t)i);

        lv_obj_t *nm = mk_label(c, sv.name[0] ? sv.name : sv.host, &lv_font_montserrat_16, C_TEXT);
        lv_obj_set_width(nm, CW - 12 - 40);
        lv_label_set_long_mode(nm, LV_LABEL_LONG_DOT);
        lv_obj_align(nm, LV_ALIGN_TOP_LEFT, 0, 12);
        char hp[96];
        snprintf(hp, sizeof(hp), "%s:%u", sv.host, sv.port);
        lv_obj_t *hl = mk_label(c, hp, &lv_font_montserrat_12, C_MUTED);
        lv_obj_set_width(hl, CW - 12 - 40);
        lv_label_set_long_mode(hl, LV_LABEL_LONG_DOT);
        lv_obj_align(hl, LV_ALIGN_TOP_LEFT, 0, 36);
        lv_obj_t *eb = mk_btn(c, LV_SYMBOL_EDIT, home_edit_cb, (void *)(intptr_t)i, BTN_NORMAL, 34, 34);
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
    store_server_put(s_edit_idx, s_edit);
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
    mk_header(scr, s_edit_idx < 0 ? "New server" : "Edit server", [](lv_event_t *) { show(SCR_HOME); });
    char port[8];
    snprintf(port, sizeof(port), "%u", s_edit.port);
    mk_field(scr, "NAME", s_edit.name, "My server", F_NAME);
    mk_field(scr, "HOST", s_edit.host, "mumble.example.com", F_HOST);
    mk_field(scr, "PORT", port, "64738", F_PORT);
    mk_field(scr, "USERNAME", s_edit.user, "(auto: RemoteStick-XXXX)", F_USER);
    mk_field(scr, "PASSWORD", s_edit.pass[0] ? "********" : "", "(none)", F_PASS);
    mk_field(scr, "CHANNEL", s_edit.channel, "(root)", F_CHAN);
    lv_obj_t *sv = mk_btn(scr, LV_SYMBOL_SAVE "  Save", edit_save_cb, nullptr, BTN_ACCENT, LV_PCT(100), 44);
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

    // top bar
    lv_obj_t *top = mk_box(scr, LV_FLEX_FLOW_ROW);
    lv_obj_set_height(top, 44);
    lv_obj_set_flex_align(top, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    mk_btn(top, LV_SYMBOL_LEFT, ses_leave_cb, nullptr, BTN_NORMAL, 36, 36);
    lv_obj_t *mid = mk_box(top, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_grow(mid, 1);
    lv_obj_set_width(mid, 1);
    lv_obj_set_style_pad_left(mid, 8, 0);
    w.ses_title = mk_label(mid, "", &lv_font_montserrat_14, C_TEXT);
    lv_obj_set_width(w.ses_title, LV_PCT(100));
    lv_label_set_long_mode(w.ses_title, LV_LABEL_LONG_DOT);
    lv_obj_t *strow = mk_box(mid, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(strow, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    w.ses_dot = lv_obj_create(strow);
    lv_obj_remove_style_all(w.ses_dot);
    lv_obj_set_size(w.ses_dot, 7, 7);
    lv_obj_set_style_radius(w.ses_dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(w.ses_dot, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(w.ses_dot, C_WARN, 0);
    w.ses_status = mk_label(strow, "Connecting", &lv_font_montserrat_12, C_MUTED);
    lv_obj_set_style_pad_left(w.ses_status, 5, 0);
    lv_obj_set_flex_grow(w.ses_status, 1);
    lv_label_set_long_mode(w.ses_status, LV_LABEL_LONG_DOT);
    lv_obj_t *k4b = mk_btn(top, "Rig", open_radio_cb, nullptr, BTN_NORMAL, 32, 36);
    lv_obj_set_style_text_font(k4b, &lv_font_montserrat_12, 0);
    mk_btn(top, LV_SYMBOL_SETTINGS, open_settings_cb, nullptr, BTN_NORMAL, 32, 36);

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
        snprintf(st, sizeof(st), "%.0f ms  -  %s", s.ping_ms, s.udp ? "UDP" : "TCP");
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
    w.set_wifi_lbl = mk_label(wc, "", &lv_font_montserrat_14, C_TEXT);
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

    // K4 radio card
    lv_obj_t *kc = mk_card(scr);
    mk_section(kc, "RADIO");
    {
        char u[64];
        snprintf(u, sizeof(u), "Station setup:\nhttp://%s", wifi_mgr_connected() ? wifi_mgr_ip() : "(no Wi-Fi)");
        lv_obj_t *ul = mk_label(kc, u, &lv_font_montserrat_12, C_MUTED);
        lv_obj_set_width(ul, LV_PCT(100));
        lv_label_set_long_mode(ul, LV_LABEL_LONG_WRAP);
    }
    mk_btn(
        kc, LV_SYMBOL_EDIT "  CW macros",
        [](lv_event_t *) {
            s_radioset_return = SCR_SETTINGS;
            show(SCR_RADIOSET);
        },
        nullptr, BTN_NORMAL, LV_PCT(100), 36);

    // Audio card
    lv_obj_t *ac = mk_card(scr);
    // Receive audio source: only radios that stream their own audio (K4 direct) have a choice
    if (store_relay().use_relay) {
        mk_section(ac, "RECEIVE AUDIO");
        lv_obj_t *nl = mk_label(ac, store_station_audio() ? "Radio audio comes straight from the station (set at the setup page)." : "Radio audio is on the station's Mumble server.", &lv_font_montserrat_12, C_MUTED);
        lv_obj_set_width(nl, LV_PCT(100));
        lv_label_set_long_mode(nl, LV_LABEL_LONG_WRAP);
    } else {
    mk_section(ac, "RECEIVE AUDIO");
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
    static const char *const src_l[] = {"Radio", "Mumble"};
    mk_choice_row(ac, src_l, 2, store_audio().source == AUDIO_SRC_MUMBLE ? 1 : 0, [](lv_event_t *e) {
        lv_obj_t *b = lv_event_get_target(e);
        int i = (int)(intptr_t)lv_obj_get_user_data(b);
        store_audio_mut().source = i ? AUDIO_SRC_MUMBLE : AUDIO_SRC_K4;
        store_save_audio();
        audio_play_flush();
        lv_obj_t *row = lv_obj_get_parent(b);
        for (uint32_t k = 0; k < lv_obj_get_child_cnt(row); k++) lv_obj_clear_state(lv_obj_get_child(row, k), LV_STATE_CHECKED);
        lv_obj_add_state(b, LV_STATE_CHECKED);
    });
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
    w.set_k4gain_lbl = mk_section(ac, "");
    lv_obj_t *gs = lv_slider_create(mk_pad_box(ac, 10));
    lv_obj_set_width(gs, LV_PCT(100));
    lv_slider_set_range(gs, 1, 8);
    lv_slider_set_value(gs, store_audio().k4_gain, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(gs, C_SURF2, 0);
    lv_obj_set_style_bg_color(gs, C_ACCENT, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(gs, C_TEXT, LV_PART_KNOB);
    {
        char b[32];
        snprintf(b, sizeof(b), "RADIO AUDIO GAIN  x%d", store_audio().k4_gain);
        set_text(w.set_k4gain_lbl, b);
    }
    lv_obj_add_event_cb(
        gs,
        [](lv_event_t *e) {
            store_audio_mut().k4_gain = (uint8_t)lv_slider_get_value(lv_event_get_target(e));
            char b[32];
            snprintf(b, sizeof(b), "RADIO AUDIO GAIN  x%d", store_audio().k4_gain);
            set_text(w.set_k4gain_lbl, b);
        },
        LV_EVENT_VALUE_CHANGED, nullptr);
    lv_obj_add_event_cb(
        gs, [](lv_event_t *) { store_save_audio(); }, LV_EVENT_RELEASED, nullptr);

    } // radio audio choice
    mk_section(ac, "SPEAKER VOLUME");
    lv_obj_t *vs = lv_slider_create(mk_pad_box(ac, 10));
    lv_obj_set_width(vs, LV_PCT(100));
    lv_slider_set_range(vs, 0, 100);
    lv_slider_set_value(vs, store_settings().volume, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(vs, C_SURF2, 0);
    lv_obj_set_style_bg_color(vs, C_ACCENT, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(vs, C_TEXT, LV_PART_KNOB);
    lv_obj_add_event_cb(
        vs,
        [](lv_event_t *e) {
            int v = lv_slider_get_value(lv_event_get_target(e));
            store_settings_mut().volume = (uint8_t)v;
            audio_set_volume((uint8_t)v);
        },
        LV_EVENT_VALUE_CHANGED, nullptr);
    lv_obj_add_event_cb(
        vs, [](lv_event_t *) { audio_beep(880, 120); }, LV_EVENT_RELEASED, nullptr);

    mk_section(ac, "RECEIVE LEVEL");
    w.set_rx_bar = lv_bar_create(ac);
    lv_obj_set_size(w.set_rx_bar, LV_PCT(100), 8);
    lv_bar_set_range(w.set_rx_bar, 0, 100);
    lv_obj_set_style_bg_color(w.set_rx_bar, C_SURF2, 0);
    lv_obj_set_style_bg_color(w.set_rx_bar, C_ACCENT, LV_PART_INDICATOR);
    lv_obj_t *tb = mk_btn(ac, LV_SYMBOL_BELL "  Test speaker", [](lv_event_t *) { audio_beep(660, 400); }, nullptr,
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
        w.set_mic_lbl[k] = mk_section(mc, "");
        lv_obj_t *sl = lv_slider_create(mk_pad_box(mc, 10));
        lv_obj_set_width(sl, LV_PCT(100));
        const MicCfg &m = store_mic();
        if (k == 0) lv_slider_set_range(sl, -10, 2); // x 3 dB: -30 .. +6
        else lv_slider_set_range(sl, -16, 16);
        lv_slider_set_value(sl, k == 0 ? m.gain_db / 3 : k == 1 ? m.bass_db : m.treble_db, LV_ANIM_OFF);
        lv_obj_set_style_bg_color(sl, C_SURF2, 0);
        lv_obj_set_style_bg_color(sl, C_ACCENT, LV_PART_INDICATOR);
        lv_obj_set_style_bg_color(sl, C_TEXT, LV_PART_KNOB);
        lv_obj_set_user_data(sl, (void *)(intptr_t)k);
        auto show_val = [](int k) {
            const MicCfg &m = store_mic();
            int v = k == 0 ? m.gain_db : k == 1 ? m.bass_db : m.treble_db;
            char b[32];
            snprintf(b, sizeof(b), "%s  %+d dB", mic_names[k], v);
            set_text(w.set_mic_lbl[k], b);
        };
        show_val(k);
        lv_obj_add_event_cb(
            sl,
            [](lv_event_t *e) {
                lv_obj_t *s = lv_event_get_target(e);
                int k = (int)(intptr_t)lv_obj_get_user_data(s);
                int v = lv_slider_get_value(s);
                MicCfg &m = store_mic_mut();
                if (k == 0) m.gain_db = (int8_t)(v * 3);
                else if (k == 1) m.bass_db = (int8_t)v;
                else m.treble_db = (int8_t)v;
                audio_set_mic(m.gain_db, m.bass_db, m.treble_db);
                const char *nm = k == 0 ? "MIC GAIN" : k == 1 ? "BASS" : "TREBLE";
                char b[32];
                snprintf(b, sizeof(b), "%s  %+d dB", nm, k == 0 ? m.gain_db : k == 1 ? m.bass_db : m.treble_db);
                set_text(w.set_mic_lbl[k], b);
            },
            LV_EVENT_VALUE_CHANGED, nullptr);
        lv_obj_add_event_cb(sl, [](lv_event_t *) { store_save_mic(); }, LV_EVENT_RELEASED, nullptr);
    }

    // Display card
    lv_obj_t *dc = mk_card(scr);
    mk_section(dc, "BRIGHTNESS");
    lv_obj_t *bs = lv_slider_create(mk_pad_box(dc, 10));
    lv_obj_set_width(bs, LV_PCT(100));
    lv_slider_set_range(bs, 64, 255);
    lv_slider_set_value(bs, store_settings().backlight, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(bs, C_SURF2, 0);
    lv_obj_set_style_bg_color(bs, C_ACCENT, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(bs, C_TEXT, LV_PART_KNOB);
    lv_obj_add_event_cb(
        bs,
        [](lv_event_t *e) {
            int v = lv_slider_get_value(lv_event_get_target(e));
            store_settings_mut().backlight = (uint8_t)v;
            board_set_backlight((uint8_t)v);
        },
        LV_EVENT_VALUE_CHANGED, nullptr);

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
        bool cur = strcmp(s_scan[i].ssid, store_settings().wifi_ssid) == 0;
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
    start_scan(); // no-op if a scan is already running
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
    UiSnapshot ms;
    mumble_app_snapshot(ms, false);
    if (ms.conn != AppConn::IDLE && ms.conn != AppConn::FAILED && ms.server_name == sc.mumble.name) return;
    ServerCfg m = sc.mumble;
    if (!m.name[0]) strlcpy(m.name, sc.name[0] ? sc.name : "Station", sizeof(m.name));
    if (!m.port) m.port = 64738;
    mumble_app_connect(m);
}

static void station_mumble_disconnect()
{
    const StationCfg &sc = store_station();
    if (!sc.mumble.host[0]) return;
    UiSnapshot ms;
    mumble_app_snapshot(ms, false);
    if (ms.conn != AppConn::IDLE && ms.server_name == sc.mumble.name) mumble_app_disconnect();
}

static void open_radio_cb(lv_event_t *) { show(SCR_RADIO); }

// Mumble button on the K4 page: the live session if there is one, else the server list.
static void open_mumble_cb(lv_event_t *)
{
    mumble_app_snapshot(s_snap, false);
    show(s_snap.conn == AppConn::IDLE ? SCR_HOME : SCR_SESSION);
}

static void radio_apply_steps(int steps)
{
    if (steps == 0 || s_k4.status != k4::Status::ONLINE) return;
    uint32_t hz = k4::step_hz(s_k4.have_step[s_rx] ? s_k4.step[s_rx] : 2);
    if (s_k4.rit_on[s_rx]) {
        int v = s_k4.rit_hz[s_rx] + steps * (int)hz;
        if (v > 9999) v = 9999;
        if (v < -9999) v = -9999;
        s_k4.rit_hz[s_rx] = v;
        k4::set_rit_offset(s_rx, v);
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

static void radio_digit_cb(lv_event_t *e)
{
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    for (int n = 0; n < 6; n++)
        if (kStepDigit[n] == idx) {
            s_k4.step[s_rx] = n;
            s_k4.have_step[s_rx] = true;
            k4::set_step(s_rx, (uint8_t)n);
        }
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
//   logo + "K4 RemoteStick" | audio path (K4 / Mumble) | Main  Sub  RIT | SSB  CW
//   SSB: push-to-talk   or   CW: six macros + speed
//   frequency | tuning dial | status + Mumble / spectrum / settings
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

// Icon tile with its caption underneath. The whole column is the touch target.
static lv_obj_t *mk_audio_choice(lv_obj_t *p, const lv_img_dsc_t *icon, const char *text, lv_event_cb_t cb,
                                 lv_obj_t **lbl_out)
{
    lv_obj_t *col = mk_box(p, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_width(col, 76);
    lv_obj_set_flex_align(col, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(col, 4, 0);
    lv_obj_add_flag(col, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(col, cb, LV_EVENT_SHORT_CLICKED, nullptr);

    lv_obj_t *tile = lv_obj_create(col);
    lv_obj_remove_style_all(tile);
    lv_obj_set_size(tile, 62, 58);
    lv_obj_set_style_radius(tile, 12, 0);
    lv_obj_set_style_bg_opa(tile, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(tile, C_SURF, 0);
    lv_obj_set_style_border_width(tile, 2, 0);
    lv_obj_set_style_border_color(tile, C_BORDER, 0);
    lv_obj_set_style_border_color(tile, C_ACCENT2, LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(tile, lv_color_hex(0x16233B), LV_STATE_CHECKED);
    lv_obj_set_style_shadow_color(tile, C_ACCENT2, LV_STATE_CHECKED);
    lv_obj_set_style_shadow_width(tile, 12, LV_STATE_CHECKED);
    lv_obj_set_style_shadow_opa(tile, LV_OPA_40, LV_STATE_CHECKED);
    lv_obj_clear_flag(tile, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(tile, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *im = lv_img_create(tile);
    lv_img_set_src(im, icon);
    lv_obj_center(im);

    lv_obj_t *l = mk_label(col, text, &lv_font_montserrat_12, C_MUTED);
    lv_obj_set_width(l, LV_PCT(100));
    lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(l, C_TEXT, LV_STATE_CHECKED);
    lv_obj_clear_flag(l, LV_OBJ_FLAG_CLICKABLE);
    *lbl_out = l;
    return tile; // the tile carries the CHECKED state; the column takes the taps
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
        k4::snapshot(s_k4);
        s_mode_hold_until = lv_tick_get() + 1500;
        set_text(w.rad_mode_lbl, mode_text(s_k4, 0));
        audio_morse(mode_text(s_k4, 0));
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
    k4::snapshot(s_k4);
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
    k4::snapshot(s_k4);
    s_vfo_sel = sel;
    s_rx = 0;          // always operate on VFO A
    s_band_shown = -2; // refresh band/mode labels straight away
    s_mode_hold_until = 0;
    s_band_hold_until = 0;
    s_band_req = -1;
}

static void build_radio()
{
    s_band_shown = -2;
    lv_obj_t *scr = mk_screen();
    lv_obj_set_style_pad_row(scr, 0, 0);
    lv_obj_set_style_pad_ver(scr, 6, 0);
    lv_obj_set_style_pad_hor(scr, 4, 0); // 164 px: the logo line needs 163
    lv_obj_set_flex_align(scr, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    k4::snapshot(s_k4);

    // ---- 1. logo line: icon, "K4" (white), "RemoteStick" (blue)
    lv_obj_t *hdr = mk_row(scr, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_height(hdr, 32);
    lv_obj_set_style_pad_column(hdr, 4, 0);
    lv_obj_t *ic = lv_img_create(hdr);
    lv_img_set_src(ic, &img_appicon_small);
    mk_label(hdr, "RemoteStick", &lv_font_montserrat_16, lv_color_hex(0x38BDF8));

    // ---- 2. audio path
    lv_obj_t *ar = mk_row(scr, LV_FLEX_ALIGN_SPACE_EVENLY);
    w.rad_aud_k4 = mk_audio_choice(ar, &img_mumbleaudio, store_relay().use_relay ? "Opus\nAudio" : "Radio\nAudio",
                                   [](lv_event_t *) { audio_select(AUDIO_SRC_K4); }, &w.rad_aud_k4_lbl);
    w.rad_aud_mb = mk_audio_choice(
        ar, &img_k4audio, "Mumble\nAudio",
        [](lv_event_t *) {
            audio_select(AUDIO_SRC_MUMBLE);
            // Join the station's Mumble server (also a retry after a failure); with none set
            // up and no server in use, go and pick one.
            mumble_app_snapshot(s_snap, false);
            if (store_station().mumble.host[0]) station_mumble_connect();
            else if (s_snap.conn == AppConn::IDLE) show(SCR_HOME);
        },
        &w.rad_aud_mb_lbl);
    // hold Mumble Audio = open the Mumble session / server list
    lv_obj_add_event_cb(lv_obj_get_parent(w.rad_aud_mb), open_mumble_cb, LV_EVENT_LONG_PRESSED, nullptr);

    // ---- 3. Main  Sub  RIT
    const lv_coord_t b3 = (CW - 12) / 3;
    lv_obj_t *vr = mk_row(scr, LV_FLEX_ALIGN_SPACE_BETWEEN);
    w.rad_m = mk_seg(vr, "Main", [](lv_event_t *) { radio_select_vfo(0); }, b3, 34);
    w.rad_s = mk_seg(vr, "Sub", [](lv_event_t *) { radio_select_vfo(1); }, b3, 34);
    w.rad_rit = mk_seg(vr, "RIT", nullptr, b3, 34);
    lv_obj_add_event_cb(
        w.rad_rit, [](lv_event_t *) { k4::set_rit(s_rx, !s_k4.rit_on[s_rx]); s_k4.rit_on[s_rx] ^= 1; },
        LV_EVENT_SHORT_CLICKED, nullptr);
    lv_obj_add_event_cb( // hold = clear the RIT offset
        w.rad_rit, [](lv_event_t *) { k4::set_rit_offset(s_rx, 0); s_k4.rit_hz[s_rx] = 0; }, LV_EVENT_LONG_PRESSED,
        nullptr);

    // ---- 4. Mode  Band (centred). Tap = next, hold = previous.
    lv_obj_t *mr = mk_row(scr, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(mr, 12, 0);
    w.rad_mode_btn = mk_btn(mr, nullptr, nullptr, nullptr, BTN_NORMAL, 72, 34);
    w.rad_mode_lbl = mk_label(w.rad_mode_btn, "Mode", &lv_font_montserrat_14, C_TEXT);
    lv_obj_center(w.rad_mode_lbl);
    lv_obj_add_event_cb(w.rad_mode_btn, [](lv_event_t *) { radio_mode_step(+1); }, LV_EVENT_SHORT_CLICKED, nullptr);
    lv_obj_add_event_cb(w.rad_mode_btn, [](lv_event_t *) { radio_mode_step(-1); }, LV_EVENT_LONG_PRESSED, nullptr);
    w.rad_band = mk_btn(mr, nullptr, nullptr, nullptr, BTN_NORMAL, 72, 34);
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
        lv_obj_set_width(l, MAC_W - 8);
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
    // speed: value on top, vertical slider below (taller than wide -> LVGL draws it vertically)
    lv_obj_t *sc = mk_box(w.rad_cw_blk, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_size(sc, SPD_W, BLK_H);
    lv_obj_set_flex_align(sc, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(sc, 4, 0);
    w.rad_speed_lbl = mk_label(sc, "--", &lv_font_montserrat_14, C_TEXT);
    lv_obj_set_style_text_align(w.rad_speed_lbl, LV_TEXT_ALIGN_CENTER, 0);
    w.rad_speed = lv_slider_create(sc);
    lv_obj_set_size(w.rad_speed, 8, 0);
    lv_obj_set_flex_grow(w.rad_speed, 1);
    lv_obj_set_style_pad_ver(w.rad_speed, 8, LV_PART_KNOB);
    lv_slider_set_range(w.rad_speed, 8, 60);
    lv_slider_set_value(w.rad_speed, s_k4.speed ? s_k4.speed : 20, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(w.rad_speed, C_SURF2, 0);
    lv_obj_set_style_bg_color(w.rad_speed, C_ACCENT, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(w.rad_speed, C_TEXT, LV_PART_KNOB);
    lv_obj_set_style_bg_color(w.rad_speed, lv_color_hex(0x3A4150), (lv_style_selector_t)LV_PART_INDICATOR | LV_STATE_DISABLED);
    lv_obj_set_ext_click_area(w.rad_speed, 14);
    lv_obj_add_event_cb(
        w.rad_speed,
        [](lv_event_t *e) {
            int v = lv_slider_get_value(lv_event_get_target(e));
            s_k4.speed = v;
            k4::set_speed(v);
            char b[8];
            snprintf(b, sizeof(b), "%d", v);
            set_text(w.rad_speed_lbl, b);
        },
        LV_EVENT_VALUE_CHANGED, nullptr);
    mk_label(sc, "wpm", &lv_font_montserrat_12, C_MUTED);
    lv_obj_add_flag(w.rad_cw_blk, LV_OBJ_FLAG_HIDDEN);

    // ---- 5c. Panadapter (its own line)
    w.rad_pan = mk_btn(scr, LV_SYMBOL_IMAGE "  Panadapter", [](lv_event_t *) { show(SCR_SPECTRUM); }, nullptr,
                       BTN_NORMAL, LV_PCT(100), 34);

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
                if (d % 20 == 0) {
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
    // (Mumble is reached through the Mumble Audio tile: tap when offline, hold for the session.)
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
    k4::snapshot(st);
    bool dragging_speed = w.rad_speed && lv_obj_has_state(w.rad_speed, LV_STATE_PRESSED);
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
        snprintf(b, sizeof(b), "%s", st.tx ? "TX" : st.split ? "Split" : "OK");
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

    // audio path
    bool k4a = store_radio_audio();
    set_checked(w.rad_aud_k4, k4a);
    set_checked(w.rad_aud_k4_lbl, k4a);
    set_checked(w.rad_aud_mb, !k4a);
    set_checked(w.rad_aud_mb_lbl, !k4a);

    // Main / Sub / RIT
    vfo_track_session();
    if (st.relay && online && st.sel >= 0) s_vfo_sel = st.sel; // the station knows the selection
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
        if (lv_slider_get_min_value(w.rad_speed) != lo || lv_slider_get_max_value(w.rad_speed) != hi)
            lv_slider_set_range(w.rad_speed, lo, hi);
    }
    // no Panadapter line for a radio without a scope (TS-590); kept when a setting turns it off
    set_hidden(w.rad_pan, online && st.relay && !st.has_scope && !st.scope_note);
    set_checked(w.rad_m, s_vfo_sel == 0);
    set_checked(w.rad_s, s_vfo_sel == 1);
    set_checked(w.rad_rit, online && st.rit_on[s_rx]);
    set_disabled(w.rad_rit, !online);
    set_disabled(w.rad_m, !online);
    set_disabled(w.rad_s, !online);

    // SSB / CW and the block below them
    uint8_t md = st.mode[s_rx];
    bool cw = online && k4::is_cw(md);
    set_disabled(w.rad_mode_btn, !online);
    if ((int32_t)(lv_tick_get() - s_mode_hold_until) >= 0)
        set_text(w.rad_mode_lbl, online && mode_text(st, s_rx)[0] ? mode_text(st, s_rx) : "Mode");
    set_hidden(w.rad_cw_blk, !cw);
    set_hidden(w.rad_ssb_blk, cw);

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
    if (online && st.rit_on[s_rx]) {
        snprintf(b, sizeof(b), "RIT %c%d.%03d", st.rit_hz[s_rx] < 0 ? '-' : '+', abs(st.rit_hz[s_rx]) / 1000,
                 abs(st.rit_hz[s_rx]) % 1000);
        set_text(w.rad_rit_lbl, b);
    } else {
        set_text(w.rad_rit_lbl, online ? (st.relay ? st.slot_lbl[s_vfo_sel ? 1 : 0] : (s_vfo_sel ? "Sub" : "Main")) : "");
    }
    set_text(w.rad_mode, online ? mode_text(st, s_rx) : "");
    set_text(w.rad_tx_lbl, st.tx ? "TX" : "");
    lv_obj_set_style_border_color(w.rad_card, st.tx ? C_DANGER : C_BORDER, 0);
    uint32_t shz = k4::step_hz(st.have_step[s_rx] ? st.step[s_rx] : 2);
    if (shz >= 1000) snprintf(b, sizeof(b), "%lu kHz", (unsigned long)(shz / 1000));
    else snprintf(b, sizeof(b), "%lu Hz", (unsigned long)shz);
    set_text(w.rad_dial_step, online ? (st.rit_on[s_rx] ? "RIT" : b) : "");

    // push-to-talk follows the selected audio path:
    //   K4 audio     -> mic streamed straight to the K4 (needs the K4 online)
    //   Mumble audio -> voice over Mumble (needs a Mumble server, not muted)
    bool mumble_path = !store_radio_audio();
    bool m_conn = s_snap.conn == AppConn::CONNECTED;
    bool no_audio = !mumble_path && online && st.relay && !st.has_audio; // station runs without audio
    bool ptt_ok = mumble_path ? (m_conn && !s_snap.self_mute) : online && !no_audio;
    bool tx_now = mumble_path ? s_snap.tx : (k4::tx_audio_active() || st.tx);
    set_disabled(w.rad_ptt, !ptt_ok);
    if (!ptt_ok && s_ui_ptt && !store_settings().latch_ptt) s_ui_ptt = false;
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
        ps = store_station().mumble.host[0] ? "tap Mumble Audio to retry" : "connect a Mumble server";
    } else if (mumble_path && s_snap.self_mute) {
        pl = "MUTED";
        ps = "unmute on the Mumble page";
    } else if (!mumble_path && !online) {
        pl = "PUSH TO TALK";
        ps = "connect the radio";
    } else if (no_audio) {
        pl = "NO STATION AUDIO";
        ps = "use Mumble Audio";
    } else {
        pl = mumble_path ? "MUMBLE PTT" : "PUSH TO TALK";
        ps = hint;
    }
    set_text(w.rad_ptt_lbl, pl);
    set_text(w.rad_ptt_sub, ps);

    // macros: enabled only when the transmit VFO is in CW; red while sending (tap = stop)
    int txrx = st.split ? 1 : 0;
    bool cw_ok = online && k4::is_cw(st.mode[txrx]);
    bool sending = online && (st.tx || st.cw_busy);
    for (int i = 0; i < CW_MACROS; i++) {
        bool has = store_radio().macro[i][0] != 0;
        set_disabled(w.rad_macro[i], !has || !(cw_ok || sending));
        set_checked(w.rad_macro[i], sending && has);
    }

    // CW speed (number above the vertical slider, "wpm" below it)
    set_disabled(w.rad_speed, !online);
    if (!dragging_speed && online && st.speed) {
        if (lv_slider_get_value(w.rad_speed) != st.speed) lv_slider_set_value(w.rad_speed, st.speed, LV_ANIM_OFF);
        snprintf(b, sizeof(b), "%d", st.speed);
        set_text(w.rad_speed_lbl, b);
    } else if (!online) {
        set_text(w.rad_speed_lbl, "--");
    }

    // Meter: S-meter (polled for the dial's receiver) or, while transmitting, forward power
    k4::smeter_enable(online ? s_rx : -1);
    float frac = 0, swr_frac = 0;
    bool txm = online && st.tx;
    set_hidden(w.rad_tx_meters, !txm);
    set_hidden(w.rad_rx_meter, txm);
    if (online && st.tx) frac = st.fwd_w / 100.0f;                      // 100 W full scale
    else if (online && st.relay && st.sm_frac >= 0) frac = st.sm_frac;     // station: S9 at SM_S9
    else if (online && st.smeter[s_rx] > 0) frac = st.smeter[s_rx] / 42.0f; // SM 0..42 assumed
    if (online && st.tx && st.swr >= 1.0f) swr_frac = (st.swr - 1.0f) / 2.0f; // 1.0 .. 3.0 full scale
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
    set_text(w.rad_sm_read, online && !st.tx && st.relay ? st.sm_text : "");
    if (online && st.tx && st.swr >= 1.0f) {
        char sb[16];
        snprintf(sb, sizeof(sb), "SWR %.1f", st.swr);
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
    static uint32_t s_fail_at = 0; // pending CONNECT FAIL (after the busy tone), 0 = none
    static bool s_back_pending = false;
    if (s_back_pending && !audio_morse_playing()) {
        // like Bye, without its AR: drop the link and the station's Mumble server
        s_back_pending = false;
        s_connect_watch = 0;
        k4::disconnect();
        station_mumble_disconnect();
        if (s_cur == SCR_RADIO || s_cur == SCR_SPECTRUM) show(SCR_STARTUP);
        else if (s_settings_return == SCR_RADIO) s_settings_return = SCR_STARTUP;
    }
    k4::State st;
    k4::snapshot(st);
    if (st.status == k4::Status::IDLE) { // Bye, never connected, or Connect not taken up yet
        s_prev = st.status;
        s_fail_at = 0;
        return;
    }
    static uint32_t s_pressed = 0;
    if (s_connect_watch) { // Connect pressed: a fresh round of announcements
        s_pressed = s_connect_watch;
        s_connect_watch = 0;
        s_back_pending = false;
        s_fail_said = s_retry_said = false;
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
        if (was != k4::Status::ONLINE) audio_morse("CONNECTED");
        s_fail_said = s_retry_said = false;
        s_fail_at = 0;
    } else if (st.status == k4::Status::FAILED || st.status == k4::Status::NO_CONFIG) {
        if (was != st.status && !s_fail_said && !s_fail_at) {
            // after the busy signal (about 4.5 s) when the station's radio is in use
            s_fail_at = (lv_tick_get() + (st.error == "Radio busy" ? 4600 : 0)) | 1;
        }
    } else if (trying && (was == k4::Status::FAILED || was == k4::Status::ONLINE) && !s_retry_said) {
        s_retry_said = true;
        if (!s_fail_at) audio_morse("RETRYING");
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

// Relay radios: the Opus / Mumble choice (radio page tiles, Settings or the web setup page).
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
        k4::snapshot(st);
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
    mumble_app_snapshot(ms, false);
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
    show(SCR_RADIO);
}

static void build_startup()
{
    lv_obj_t *scr = mk_screen();
    lv_obj_set_style_pad_ver(scr, 18, 0);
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
    mk_spacer(scr, 26);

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
    mk_spacer(scr, 18);

    // Not set up: where to do it
    w.st_setup_card = mk_card(scr);
    lv_obj_set_style_pad_all(w.st_setup_card, 12, 0);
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
                            "Copyright (c) 2026 by\nGerry Hull, W1VE.\nMIT Licensed.\nCode:\n"
                            "https://github.com/\nw1ve/remotestick-public",
                            &lv_font_montserrat_12, lv_color_hex(0x6B7489));
    lv_obj_set_width(cp, LV_PCT(100));
    lv_label_set_long_mode(cp, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(cp, LV_TEXT_ALIGN_CENTER, 0);
    // lower right: Wi-Fi icon and the stick's address
    mk_spacer(scr, 4);
    lv_obj_t *wc = mk_row(scr, LV_FLEX_ALIGN_END);
    lv_obj_set_style_pad_column(wc, 4, 0);
    w.st_wifi_icon = mk_label(wc, LV_SYMBOL_WIFI, &lv_font_montserrat_14, C_MUTED);
    w.st_wifi_ip = mk_label(wc, "", &lv_font_montserrat_12, C_MUTED);
    go(scr);
}

static void startup_update()
{
    const Settings &stt = store_settings();
    bool up = wifi_mgr_connected();
    char b[80];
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
        int r = up ? wifi_mgr_rssi() : -100;
        lv_color_t c = !up ? C_MUTED : r > -60 ? C_OK : (r > -75 ? C_WARN : C_DANGER);
        if (lv_color_to32(lv_obj_get_style_text_color(w.st_wifi_icon, 0)) != lv_color_to32(c))
            lv_obj_set_style_text_color(w.st_wifi_icon, c, 0);
        set_text(w.st_wifi_ip, up ? wifi_mgr_ip() : (stt.wifi_ssid[0] ? "connecting" : "no Wi-Fi"));
        static int s_logged = 0;
        if (s_logged < 3 && up) { // layout check: the corner must sit inside the 640 px page
            s_logged++;
            lv_area_t a;
            lv_obj_get_coords(lv_obj_get_parent(w.st_wifi_ip), &a);
            ESP_LOGI("ui", "startup wifi corner y %d..%d (page %d)", (int)a.y1, (int)a.y2, (int)lv_obj_get_height(lv_scr_act()));
        }
    }

    // Wi-Fi up but not set up: only the pointer to the web page. Set up: name + Connect.
    bool ready = store_station_ready();
    set_hidden(w.st_setup_card, !up || ready);
    set_hidden(w.st_name, !ready);
    set_hidden(w.st_k4_ip, !ready);
    set_hidden(w.st_k4_btn, !ready);
    set_hidden(w.st_url, !ready || !up);
    if (up && !ready) {
        snprintf(b, sizeof(b), "Go to\nhttp://%s\nto configure setup", wifi_mgr_ip());
        set_text(w.st_setup_lbl, b);
    }
    if (ready) {
        const StationCfg &sc = store_station();
        set_text(w.st_name, sc.name);
        k4::State ks;
        k4::snapshot(ks);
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
    mumble_app_snapshot(s_snap, false);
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
    k4::snapshot(s_k4);
    if (k4::spectrum_get(s_rx, s_pf, s_pf_seq)) {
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
    mumble_app_snapshot(s_snap, false);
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
    k4::snapshot(s_k4);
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
        mk_value_row(scr, l, r.macro[i], "(empty)", radioset_field_cb, (void *)(intptr_t)(10 + i));
    }
    char u[80];
    snprintf(u, sizeof(u), "The station, relay and Mumble server are set up at http://%s",
             wifi_mgr_connected() ? wifi_mgr_ip() : "<stick address>");
    lv_obj_t *hint = mk_label(scr, u, &lv_font_montserrat_12, lv_color_hex(0x5B6375));
    lv_obj_set_width(hint, LV_PCT(100));
    lv_label_set_long_mode(hint, LV_LABEL_LONG_WRAP);
    go(scr);
}

// ---------------------------------------------------------------- periodic update
static void wifi_status_text(char *buf, size_t n)
{
    const Settings &st = store_settings();
    if (wifi_mgr_connected()) snprintf(buf, n, "%s  -  %d dBm", st.wifi_ssid, wifi_mgr_rssi());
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

static void ui_timer_cb(lv_timer_t *)
{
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
        mumble_app_snapshot(s_snap, false);
        if (s_snap.list_version != s_list_shown) mumble_app_snapshot(s_snap, true);
        session_update();
        break;
    }
    case SCR_SETTINGS:
        wifi_status_text(b, sizeof(b));
        set_text(w.set_wifi_lbl, b);
        snprintf(b, sizeof(b), "IP %s", wifi_mgr_ip());
        set_text(w.set_ip_lbl, b);
        {
            int ml = audio_mic_level();
            lv_bar_set_value(w.set_mic_bar, ml, LV_ANIM_OFF);
            // the top of the scale (above about -6 dBFS) is red: too hot
            lv_obj_set_style_bg_color(w.set_mic_bar, ml > 88 ? C_DANGER : ml > 75 ? C_WARN : C_OK, LV_PART_INDICATOR);
            lv_bar_set_value(w.set_rx_bar, audio_out_level(), LV_ANIM_OFF);
        }
        break;
    case SCR_RADIO:
        mumble_app_snapshot(s_snap, false);
        radio_update();
        break;
    case SCR_SPECTRUM: break; // has its own fast timer
    case SCR_STARTUP: startup_update(); break;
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
    // Both receive the same PTT; each acts only when it is the selected audio path.
    mumble_app_set_ptt(ptt);
    k4::set_ptt(ptt);
    boot_prev = boot;
}

void ui_init()
{
    if (!display_lock(-1)) return;
    styles_init();
    lv_disp_t *d = lv_disp_get_default();
    lv_theme_t *th = lv_theme_default_init(d, C_ACCENT, C_ACCENT2, true, &lv_font_montserrat_14);
    lv_disp_set_theme(d, th);
    lv_obj_set_style_bg_color(lv_scr_act(), C_BG, 0);

    // Start on the startup page (logo, Wi-Fi status, Connect K4).
    // The last Mumble server (if any) is reconnected in the background.
    int last = store_settings().last_server;
    if (last >= 0 && last < store_server_count() && store_settings().wifi_ssid[0]) mumble_app_connect(store_server(last));
    show(SCR_STARTUP);
    lv_timer_create(ui_timer_cb, 150, nullptr);
    lv_timer_create(ptt_timer_cb, 30, nullptr);
    display_unlock();
}
