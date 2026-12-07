#include "menu_ui.h"
#include "recorder_ui.h"
#include <stdio.h>

bool ui_menu_mode = true;

static lv_obj_t *menu_scr = nullptr;
static lv_obj_t *roller = nullptr;

static const lv_color_t ACCENT = LV_COLOR_MAKE(0x00, 0xC8, 0xFF);

// Add or remove apps here. More than 3 shows the arrow and scrolls.
static const char *kGames[] = {"Clicker", "Rocket", "Pong"};
static const char *kHack[]  = {"spoofer", "wall sensor", "laser mic"};

// ---------- navigation ----------
static void show_menu() {
    ui_menu_mode = true;
    lv_group_t *g = lv_group_get_default();
    lv_group_remove_all_objs(g);
    lv_group_add_obj(g, roller);
    lv_group_focus_obj(roller);
    lv_screen_load(menu_scr);
}

static void go_back() {
    lv_obj_t *old = lv_screen_active();
    show_menu();
    lv_obj_delete_async(old);   // free the app screen we just left
}

static void back_ev(lv_event_t *) { go_back(); }

// ---------- app grid screen (Games, Hacking tools) ----------
static void item_ev(lv_event_t *e) {
    printf("open %s\n", (const char *)lv_event_get_user_data(e));
}

static void row_scroll_ev(lv_event_t *e) {
    lv_obj_t *row = (lv_obj_t *)lv_event_get_target(e);
    lv_obj_t *arrow = (lv_obj_t *)lv_event_get_user_data(e);
    if (lv_obj_get_scroll_right(row) > 0) lv_obj_remove_flag(arrow, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(arrow, LV_OBJ_FLAG_HIDDEN);
}

static lv_obj_t *make_back(lv_obj_t *scr) {
    lv_obj_t *back = lv_button_create(scr);
    lv_obj_set_style_bg_opa(back, LV_OPA_TRANSP, 0);
    lv_obj_set_style_shadow_width(back, 0, 0);
    lv_obj_set_style_outline_width(back, 2, LV_STATE_FOCUSED);
    lv_obj_set_style_outline_color(back, ACCENT, LV_STATE_FOCUSED);
    lv_obj_align(back, LV_ALIGN_TOP_RIGHT, -4, 2);
    lv_obj_t *l = lv_label_create(back);
    lv_label_set_text(l, "Back");
    lv_obj_set_style_text_color(l, lv_color_white(), 0);
    lv_obj_add_event_cb(back, back_ev, LV_EVENT_CLICKED, nullptr);
    return back;
}

static void open_grid(const char *title, const char **names, int n) {
    ui_menu_mode = false;

    lv_obj_t *scr = lv_obj_create(nullptr);
    lv_obj_set_style_bg_color(scr, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *t = lv_label_create(scr);
    lv_label_set_text(t, title);
    lv_obj_set_style_text_font(t, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(t, lv_color_white(), 0);
    lv_obj_align(t, LV_ALIGN_TOP_LEFT, 12, 8);

    lv_obj_t *back = make_back(scr);

    // scrolling row of apps
    lv_obj_t *row = lv_obj_create(scr);
    lv_obj_set_size(row, 320, 100);
    lv_obj_align(row, LV_ALIGN_TOP_LEFT, 0, 38);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(row, 0, 0);
    lv_obj_set_style_pad_all(row, 0, 0);
    lv_obj_set_style_pad_left(row, 12, 0);
    lv_obj_set_style_pad_right(row, 12, 0);
    lv_obj_set_style_pad_column(row, 12, 0);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_scroll_snap_x(row, LV_SCROLL_SNAP_START);
    lv_obj_set_scrollbar_mode(row, LV_SCROLLBAR_MODE_OFF);

    lv_group_t *g = lv_group_get_default();
    lv_group_remove_all_objs(g);
    lv_group_add_obj(g, back);

    lv_obj_t *first = nullptr;
    for (int i = 0; i < n; i++) {
        lv_obj_t *cell = lv_obj_create(row);
        lv_obj_set_size(cell, 88, 96);
        lv_obj_set_style_bg_opa(cell, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(cell, 0, 0);
        lv_obj_set_style_pad_all(cell, 0, 0);
        lv_obj_remove_flag(cell, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_flex_flow(cell, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(cell, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_row(cell, 6, 0);

        lv_obj_t *b = lv_button_create(cell);
        lv_obj_set_size(b, 68, 68);
        lv_obj_set_style_radius(b, 10, 0);
        lv_obj_set_style_bg_color(b, lv_color_hex(0xCBD2DB), 0);
        lv_obj_set_style_shadow_width(b, 0, 0);
        lv_obj_set_style_outline_width(b, 3, LV_STATE_FOCUSED);
        lv_obj_set_style_outline_color(b, ACCENT, LV_STATE_FOCUSED);
        lv_obj_set_style_outline_pad(b, 2, LV_STATE_FOCUSED);
        lv_obj_add_event_cb(b, item_ev, LV_EVENT_CLICKED, (void *)names[i]);

        lv_obj_t *l = lv_label_create(cell);
        lv_label_set_text(l, names[i]);
        lv_obj_set_style_text_color(l, lv_color_white(), 0);

        lv_group_add_obj(g, b);
        if (!first) first = b;
    }

    // arrow = more apps to the right
    lv_obj_t *arrow = lv_label_create(scr);
    lv_label_set_text(arrow, LV_SYMBOL_RIGHT);
    lv_obj_set_style_text_font(arrow, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(arrow, lv_color_white(), 0);
    lv_obj_align(arrow, LV_ALIGN_BOTTOM_RIGHT, -14, -6);
    if (n <= 3) lv_obj_add_flag(arrow, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_event_cb(row, row_scroll_ev, LV_EVENT_SCROLL, arrow);

    lv_group_focus_obj(first);
    lv_screen_load(scr);
}

static void open_recorder() {
    ui_menu_mode = false;
    lv_screen_load(recorder_ui_create(go_back));
}

// ---------- main menu ----------
static void roller_ev(lv_event_t *) {
    switch (lv_roller_get_selected(roller)) {
        case 0: open_grid("Games", kGames, 3); break;
        case 1: open_grid("Hacking tools", kHack, 3); break;
        case 2: printf("TO-DO not built yet\n"); break;
        case 3: printf("Settings not built yet\n"); break;
        case 4: open_recorder(); break;
    }
}

void menu_ui_init() {
    menu_scr = lv_obj_create(nullptr);
    lv_obj_set_style_bg_color(menu_scr, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(menu_scr, LV_OPA_COVER, 0);
    lv_obj_remove_flag(menu_scr, LV_OBJ_FLAG_SCROLLABLE);

    // clock + battery (static placeholders for now)
    lv_obj_t *clock = lv_label_create(menu_scr);
    lv_label_set_text(clock, "13:00");
    lv_obj_set_style_text_color(clock, lv_color_white(), 0);
    lv_obj_align(clock, LV_ALIGN_TOP_LEFT, 12, 10);

    lv_obj_t *bat = lv_label_create(menu_scr);
    lv_label_set_text(bat, LV_SYMBOL_BATTERY_FULL);
    lv_obj_set_style_text_color(bat, lv_color_hex(0x4CD964), 0);
    lv_obj_align(bat, LV_ALIGN_TOP_LEFT, 12, 32);

    // roller = the curved app list
    roller = lv_roller_create(menu_scr);
    lv_roller_set_options(roller, "Games\nHacking tools\nTO-DO\nSettings\nRecorder",
                          LV_ROLLER_MODE_NORMAL);
    lv_roller_set_visible_row_count(roller, 5);
    lv_obj_set_width(roller, 210);
    lv_obj_align(roller, LV_ALIGN_RIGHT_MID, -10, 0);

    lv_obj_set_style_bg_opa(roller, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(roller, 0, 0);
    lv_obj_set_style_outline_width(roller, 0, LV_STATE_FOCUSED);
    lv_obj_set_style_text_font(roller, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_align(roller, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_style_text_color(roller, lv_color_hex(0x8A8A8A), 0);

    lv_obj_set_style_bg_opa(roller, LV_OPA_TRANSP, LV_PART_SELECTED);
    lv_obj_set_style_text_color(roller, lv_color_white(), LV_PART_SELECTED);
    lv_obj_set_style_text_font(roller, &lv_font_montserrat_20, LV_PART_SELECTED);
    lv_obj_set_style_text_align(roller, LV_TEXT_ALIGN_RIGHT, LV_PART_SELECTED);

    lv_obj_add_event_cb(roller, roller_ev, LV_EVENT_CLICKED, nullptr);

    show_menu();
}
