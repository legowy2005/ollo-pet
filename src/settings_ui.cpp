#include "settings_ui.h"
#include "rtc_soft.h"
#include "theme.h"
#include "app_config.h"
#include "menu_ui.h"
#include "ble_sync.h"
#include "rec_list_ui.h"

#define ACCENT lv_color_hex(0x00C8FF)

enum Page { P_LIST, P_CLOCK, P_THEME };

// On every page: sel 0 = Back, 1 and 2 = the two choices
static Page page = P_LIST;
static int sel = 1;
static bool editing = false;
static int hour_v = 0, min_v = 0;
static void (*back_cb)() = nullptr;

static lv_obj_t *scr, *title, *b_back, *l_back;
static lv_obj_t *c_list, *c_clock, *c_theme;
static lv_obj_t *row_box[2][4], *row_lbl[2][4];   // [0] = list rows (Clock, Themes, Bluetooth, Recordings), [1] = theme rows
static lv_obj_t *tick[2];                         // check marks next to Dark / Light
static lv_obj_t *box_h, *box_m, *l_h, *l_m, *l_cap, *l_colon, *l_hint;

static void style_row(lv_obj_t *box, lv_obj_t *lbl, bool selected) {
    lv_obj_set_style_outline_width(box, selected ? 3 : 0, 0);
    lv_obj_set_style_bg_color(box, theme_box(), 0);
    lv_obj_set_style_text_color(lbl, theme_fg(), 0);
}

static void style_box(lv_obj_t *box, lv_obj_t *lbl, bool selected, bool edit) {
    lv_obj_set_style_outline_width(box, selected ? 3 : 0, 0);
    lv_obj_set_style_bg_color(box, edit ? ACCENT : theme_box(), 0);
    lv_obj_set_style_text_color(lbl, edit ? lv_color_black() : theme_fg(), 0);
}

static void show(lv_obj_t *o, bool on) {
    if (on) lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}

static void refresh() {
    lv_obj_set_style_bg_color(scr, theme_bg(), 0);
    lv_obj_set_style_text_color(title, theme_fg(), 0);
    lv_obj_set_style_text_color(l_back, theme_fg(), 0);
    lv_obj_set_style_text_color(l_cap, theme_dim(), 0);
    lv_obj_set_style_text_color(l_hint, theme_dim(), 0);
    lv_obj_set_style_text_color(l_colon, theme_fg(), 0);

    show(c_list, page == P_LIST);
    show(c_clock, page == P_CLOCK);
    show(c_theme, page == P_THEME);
    lv_label_set_text(title, page == P_LIST ? "Settings" : page == P_CLOCK ? "Clock" : "Themes");
    lv_obj_set_style_outline_width(b_back, sel == 0 ? 2 : 0, 0);

    for (int r = 0; r < 2; r++) {
        for (int i = 0; i < 4; i++) {
            if (row_box[r][i]) style_row(row_box[r][i], row_lbl[r][i], sel == i + 1);
        }
    }
    lv_label_set_text(row_lbl[0][2], ble_sync_enabled() ? "Bluetooth: On" : "Bluetooth: Off");
    lv_obj_set_style_text_color(tick[0], ACCENT, 0);
    lv_obj_set_style_text_color(tick[1], ACCENT, 0);
    if (g_cfg.theme == 0) { lv_obj_remove_flag(tick[0], LV_OBJ_FLAG_HIDDEN); lv_obj_add_flag(tick[1], LV_OBJ_FLAG_HIDDEN); }
    else { lv_obj_add_flag(tick[0], LV_OBJ_FLAG_HIDDEN); lv_obj_remove_flag(tick[1], LV_OBJ_FLAG_HIDDEN); }

    lv_label_set_text_fmt(l_h, "%02d", hour_v);
    lv_label_set_text_fmt(l_m, "%02d", min_v);
    style_box(box_h, l_h, sel == 1, editing && sel == 1);
    style_box(box_m, l_m, sel == 2, editing && sel == 2);
    show(l_hint, page != P_LIST);   // the list page needs the room
    lv_label_set_text(l_hint, page == P_CLOCK ? (editing ? "W / S = change     Space = set"
                                                         : "A / D = pick     Space = edit")
                                              : "W / S = move     Space = select");
}

static void key_ev(lv_event_t *e) {
    uint32_t k = lv_event_get_key(e);

    if (page == P_CLOCK) {
        if (editing) {
            int d = 0;
            if (k == LV_KEY_UP || k == LV_KEY_RIGHT) d = 1;
            else if (k == LV_KEY_DOWN || k == LV_KEY_LEFT) d = -1;
            if (d) {
                if (sel == 1) hour_v = (hour_v + d + 24) % 24;
                else min_v = (min_v + d + 60) % 60;
            } else if (k == LV_KEY_ENTER) {
                rtc_set(hour_v, min_v);
                editing = false;
            }
        } else {
            if (k == LV_KEY_UP) sel = 0;
            else if (k == LV_KEY_DOWN) { if (sel == 0) sel = 1; }
            else if (k == LV_KEY_LEFT) { if (sel == 2) sel = 1; }
            else if (k == LV_KEY_RIGHT) { if (sel == 1) sel = 2; }
            else if (k == LV_KEY_ENTER) {
                if (sel == 0) { page = P_LIST; sel = 1; }
                else editing = true;
            }
        }
    } else {
        if (k == LV_KEY_UP || k == LV_KEY_LEFT) { if (sel > 0) sel--; }
        else if (k == LV_KEY_DOWN || k == LV_KEY_RIGHT) { if (sel < (page == P_LIST ? 4 : 2)) sel++; }
        else if (k == LV_KEY_ENTER) {
            if (page == P_LIST) {
                if (sel == 0) { if (back_cb) back_cb(); return; }
                if (sel == 1) { page = P_CLOCK; sel = 1; hour_v = rtc_hour(); min_v = rtc_minute(); editing = false; }
                else if (sel == 2) { page = P_THEME; sel = g_cfg.theme ? 2 : 1; }
                else if (sel == 3) ble_sync_set_enabled(!ble_sync_enabled());   // Bluetooth on/off
                else { rec_list_open(); return; }
            } else {   // themes
                if (sel == 0) { page = P_LIST; sel = 2; }
                else {
                    g_cfg.theme = (sel == 2) ? 1 : 0;
                    config_save();
                    menu_ui_apply_theme();
                }
            }
        }
    }
    refresh();
}

static lv_obj_t *make_container(lv_obj_t *parent) {
    lv_obj_t *c = lv_obj_create(parent);
    lv_obj_set_size(c, 320, 130);
    lv_obj_set_pos(c, 0, 36);
    lv_obj_set_style_bg_opa(c, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(c, 0, 0);
    lv_obj_set_style_pad_all(c, 0, 0);
    lv_obj_remove_flag(c, LV_OBJ_FLAG_SCROLLABLE);
    return c;
}

static void make_row(lv_obj_t *parent, int idx, int r, const char *text) {
    lv_obj_t *b = lv_obj_create(parent);
    lv_obj_set_size(b, 220, 26);
    lv_obj_align(b, LV_ALIGN_TOP_MID, 0, 2 + idx * 31);
    lv_obj_set_style_radius(b, 12, 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(b, 0, 0);
    lv_obj_set_style_pad_all(b, 0, 0);
    lv_obj_set_style_outline_color(b, ACCENT, 0);
    lv_obj_set_style_outline_pad(b, 2, 0);
    lv_obj_set_style_outline_width(b, 0, 0);
    lv_obj_remove_flag(b, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *l = lv_label_create(b);
    lv_label_set_text(l, text);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_20, 0);
    lv_obj_center(l);
    row_box[r][idx] = b;
    row_lbl[r][idx] = l;
}

static lv_obj_t *make_box(lv_obj_t *parent, int x_off, lv_obj_t **lbl) {
    lv_obj_t *b = lv_obj_create(parent);
    lv_obj_set_size(b, 84, 58);
    lv_obj_align(b, LV_ALIGN_CENTER, x_off, 0);
    lv_obj_set_style_radius(b, 12, 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(b, 0, 0);
    lv_obj_set_style_pad_all(b, 0, 0);
    lv_obj_set_style_outline_color(b, ACCENT, 0);
    lv_obj_set_style_outline_pad(b, 2, 0);
    lv_obj_set_style_outline_width(b, 0, 0);
    lv_obj_remove_flag(b, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *l = lv_label_create(b);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_28, 0);
    lv_obj_center(l);
    *lbl = l;
    return b;
}

lv_obj_t *settings_ui_create(void (*on_back)()) {
    back_cb = on_back;
    page = P_LIST;
    sel = 1;
    editing = false;
    hour_v = rtc_hour();
    min_v = rtc_minute();

    scr = lv_obj_create(nullptr);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLL_WITH_ARROW);

    title = lv_label_create(scr);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_20, 0);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 12, 8);

    b_back = lv_button_create(scr);
    lv_obj_set_style_bg_opa(b_back, LV_OPA_TRANSP, 0);
    lv_obj_set_style_shadow_width(b_back, 0, 0);
    lv_obj_set_style_outline_color(b_back, ACCENT, 0);
    lv_obj_set_style_outline_width(b_back, 0, 0);
    lv_obj_align(b_back, LV_ALIGN_TOP_RIGHT, -4, 2);
    l_back = lv_label_create(b_back);
    lv_label_set_text(l_back, "Back");

    // page 1: Clock / Themes
    c_list = make_container(scr);
    make_row(c_list, 0, 0, "Clock");
    make_row(c_list, 1, 0, "Themes");
    make_row(c_list, 2, 0, "Bluetooth");
    make_row(c_list, 3, 0, "Recordings");

    // page 2: set the time
    c_clock = make_container(scr);
    l_cap = lv_label_create(c_clock);
    lv_label_set_text(l_cap, "Set time");
    lv_obj_align(l_cap, LV_ALIGN_TOP_MID, 0, 0);
    box_h = make_box(c_clock, -56, &l_h);
    box_m = make_box(c_clock, 56, &l_m);
    lv_obj_align(box_h, LV_ALIGN_CENTER, -56, -6);
    lv_obj_align(box_m, LV_ALIGN_CENTER, 56, -6);
    l_colon = lv_label_create(c_clock);
    lv_label_set_text(l_colon, ":");
    lv_obj_set_style_text_font(l_colon, &lv_font_montserrat_28, 0);
    lv_obj_align(l_colon, LV_ALIGN_CENTER, 0, -10);

    // page 3: Dark / Light
    c_theme = make_container(scr);
    make_row(c_theme, 0, 1, "Dark mode");
    make_row(c_theme, 1, 1, "Light mode");
    for (int i = 0; i < 2; i++) {
        tick[i] = lv_label_create(row_box[1][i]);
        lv_label_set_text(tick[i], LV_SYMBOL_OK);
        lv_obj_align(tick[i], LV_ALIGN_RIGHT_MID, -12, 0);
    }

    l_hint = lv_label_create(scr);
    lv_obj_align(l_hint, LV_ALIGN_BOTTOM_MID, 0, -6);

    refresh();

    lv_obj_add_event_cb(scr, key_ev, LV_EVENT_KEY, nullptr);
    lv_group_t *g = lv_group_get_default();
    lv_group_remove_all_objs(g);
    lv_group_add_obj(g, scr);
    lv_group_focus_obj(scr);
    return scr;
}
