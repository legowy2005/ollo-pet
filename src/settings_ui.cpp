#include "settings_ui.h"
#include "rtc_soft.h"

#define ACCENT lv_color_hex(0x00C8FF)
#define BOX_BG lv_color_hex(0x1E1E1E)

enum Sel { S_BACK, S_HOUR, S_MIN };

static int sel = S_HOUR;
static bool editing = false;
static int hour_v = 0, min_v = 0;
static void (*back_cb)() = nullptr;

static lv_obj_t *b_back, *box_h, *box_m, *l_h, *l_m, *l_hint;

static void style_box(lv_obj_t *box, lv_obj_t *lbl, bool selected, bool edit) {
    lv_obj_set_style_outline_width(box, selected ? 3 : 0, 0);
    lv_obj_set_style_bg_color(box, edit ? ACCENT : BOX_BG, 0);
    lv_obj_set_style_text_color(lbl, edit ? lv_color_black() : lv_color_white(), 0);
}

static void refresh() {
    lv_label_set_text_fmt(l_h, "%02d", hour_v);
    lv_label_set_text_fmt(l_m, "%02d", min_v);
    style_box(box_h, l_h, sel == S_HOUR, editing && sel == S_HOUR);
    style_box(box_m, l_m, sel == S_MIN, editing && sel == S_MIN);
    lv_obj_set_style_outline_width(b_back, sel == S_BACK ? 2 : 0, 0);
    lv_label_set_text(l_hint, editing ? "W / S = change     Space = set"
                                      : "A / D = pick     Space = edit");
}

static void key_ev(lv_event_t *e) {
    uint32_t k = lv_event_get_key(e);
    if (editing) {
        int d = 0;
        if (k == LV_KEY_UP || k == LV_KEY_RIGHT) d = 1;
        else if (k == LV_KEY_DOWN || k == LV_KEY_LEFT) d = -1;
        if (d) {
            if (sel == S_HOUR) hour_v = (hour_v + d + 24) % 24;
            else min_v = (min_v + d + 60) % 60;
        } else if (k == LV_KEY_ENTER) {
            rtc_set(hour_v, min_v);
            editing = false;
        }
    } else {
        if (k == LV_KEY_UP) sel = S_BACK;
        else if (k == LV_KEY_DOWN) { if (sel == S_BACK) sel = S_HOUR; }
        else if (k == LV_KEY_LEFT) { if (sel == S_MIN) sel = S_HOUR; }
        else if (k == LV_KEY_RIGHT) { if (sel == S_HOUR) sel = S_MIN; }
        else if (k == LV_KEY_ENTER) {
            if (sel == S_BACK) { if (back_cb) back_cb(); return; }
            editing = true;
        }
    }
    refresh();
}

static lv_obj_t *make_box(lv_obj_t *scr, int x_off, lv_obj_t **lbl) {
    lv_obj_t *b = lv_obj_create(scr);
    lv_obj_set_size(b, 84, 58);
    lv_obj_align(b, LV_ALIGN_CENTER, x_off, -2);
    lv_obj_set_style_radius(b, 12, 0);
    lv_obj_set_style_bg_color(b, BOX_BG, 0);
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
    sel = S_HOUR;
    editing = false;
    hour_v = rtc_hour();
    min_v = rtc_minute();

    lv_obj_t *scr = lv_obj_create(nullptr);
    lv_obj_set_style_bg_color(scr, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLL_WITH_ARROW);

    lv_obj_t *title = lv_label_create(scr);
    lv_label_set_text(title, "Settings");
    lv_obj_set_style_text_font(title, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(title, lv_color_white(), 0);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 12, 8);

    b_back = lv_button_create(scr);
    lv_obj_set_style_bg_opa(b_back, LV_OPA_TRANSP, 0);
    lv_obj_set_style_shadow_width(b_back, 0, 0);
    lv_obj_set_style_outline_color(b_back, ACCENT, 0);
    lv_obj_set_style_outline_width(b_back, 0, 0);
    lv_obj_align(b_back, LV_ALIGN_TOP_RIGHT, -4, 2);
    lv_obj_t *bl = lv_label_create(b_back);
    lv_label_set_text(bl, "Back");
    lv_obj_set_style_text_color(bl, lv_color_white(), 0);

    lv_obj_t *cap = lv_label_create(scr);
    lv_label_set_text(cap, "Set time");
    lv_obj_set_style_text_color(cap, lv_color_hex(0x8A8A8A), 0);
    lv_obj_align(cap, LV_ALIGN_CENTER, 0, -52);

    box_h = make_box(scr, -56, &l_h);
    box_m = make_box(scr, 56, &l_m);

    lv_obj_t *colon = lv_label_create(scr);
    lv_label_set_text(colon, ":");
    lv_obj_set_style_text_font(colon, &lv_font_montserrat_28, 0);
    lv_obj_set_style_text_color(colon, lv_color_white(), 0);
    lv_obj_align(colon, LV_ALIGN_CENTER, 0, -4);

    l_hint = lv_label_create(scr);
    lv_obj_set_style_text_color(l_hint, lv_color_hex(0x8A8A8A), 0);
    lv_obj_align(l_hint, LV_ALIGN_BOTTOM_MID, 0, -10);

    refresh();

    lv_obj_add_event_cb(scr, key_ev, LV_EVENT_KEY, nullptr);
    lv_group_t *g = lv_group_get_default();
    lv_group_remove_all_objs(g);
    lv_group_add_obj(g, scr);
    lv_group_focus_obj(scr);
    return scr;
}
