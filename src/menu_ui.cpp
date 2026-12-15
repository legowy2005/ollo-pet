#include "menu_ui.h"
#include "app_config.h"
#include "recorder_ui.h"
#include "settings_ui.h"
#include "rtc_soft.h"
#include "ble_sync.h"
#include "theme.h"
#include <stdio.h>
#include <string.h>
#include <math.h>

bool ui_raw_keys = true;

#define ACCENT lv_color_hex(0x00C8FF)

// ---------- known apps (id used in config -> name shown on screen) ----------
struct AppInfo { const char *id; const char *name; bool folder; };
static const AppInfo kApps[] = {
    {"games", "Games", true}, {"hacking", "Hacking tools", true}, {"todo", "TO-DO", false},
    {"settings", "Settings", false}, {"recorder", "Recorder", false},
    {"sync", "Sync", false},
    {"clicker", "Clicker", false}, {"rocket", "Rocket", false}, {"pong", "Pong", false},
    {"spoofer", "spoofer", false}, {"wall_sensor", "wall sensor", false}, {"laser_mic", "laser mic", false},
};
static const int kAppCount = sizeof(kApps) / sizeof(kApps[0]);

// catalog accessors, used by the BLE sync so the editor never needs its own copy of this list
int menu_ui_app_count() { return kAppCount; }
const char *menu_ui_app_id(int i) { return kApps[i].id; }
const char *menu_ui_app_name(int i) { return kApps[i].name; }
bool menu_ui_app_is_folder(int i) { return kApps[i].folder; }

static const char *app_name(const char *id) {
    const char *custom = config_name(id);   // renamed, or an app installed from the editor
    if (custom) return custom;
    for (const AppInfo &a : kApps)
        if (strcmp(a.id, id) == 0) return a.name;
    return nullptr;   // unknown id (ignored)
}

// ---------- main menu (fan-style list) ----------
// Items sit on a circle whose centre is just off the right edge of the screen. Each label's
// right end touches the circle and the text points at the centre, so the list reads as a wheel.
// The editor preview (PetEditor.tsx) uses the same numbers.
static const float CX = 345.0f, CY = 86.0f;   // centre of the wheel
static const float R_IN = 84.0f;               // radius the text ends touch
static const float STEP_DEG = 22.0f;           // angle between two items
static const int LBL_W = 210, LBL_H = 36;

static lv_obj_t *menu_scr = nullptr;
static int n_menu = 0;
static char menu_id[CFG_MAX_ITEMS][16];
static lv_obj_t *item_lbl[CFG_MAX_ITEMS];
static lv_obj_t *clock_lbl = nullptr;
static lv_obj_t *date_lbl = nullptr;
static lv_obj_t *bat_lbl = nullptr;
static int32_t pos_x100 = 0;          // animated wheel position (item index x100)
static int sel_idx = 0;
static int last_clock = -1;

// ---------- helpers ----------
static lv_obj_t *new_screen() {
    lv_obj_t *s = lv_obj_create(nullptr);
    lv_obj_set_style_bg_color(s, theme_bg(), 0);
    lv_obj_set_style_bg_opa(s, LV_OPA_COVER, 0);
    lv_obj_remove_flag(s, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(s, LV_OBJ_FLAG_SCROLL_WITH_ARROW);
    return s;
}

// the screen itself receives the keys
static void focus_screen(lv_obj_t *s) {
    lv_group_t *g = lv_group_get_default();
    lv_group_remove_all_objs(g);
    lv_group_add_obj(g, s);
    lv_group_focus_obj(s);
}

static void clock_tick(lv_timer_t *) {
    static const char *WD[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    int h = rtc_hour(), m = rtc_minute(), d = rtc_day();
    int v = (d * 24 + h) * 60 + m;
    if (v == last_clock) return;
    last_clock = v;
    lv_label_set_text_fmt(clock_lbl, "%02d:%02d", h, m);
    lv_label_set_text_fmt(date_lbl, "%s, %d", WD[rtc_weekday()], d);
}

// recolour the main menu (called when the theme changes and whenever the menu is shown)
void menu_ui_apply_theme() {
    if (!menu_scr) return;
    lv_obj_set_style_bg_color(menu_scr, theme_bg(), 0);
    lv_obj_set_style_text_color(clock_lbl, theme_fg(), 0);
    lv_obj_set_style_text_color(date_lbl, theme_dim(), 0);
}

static void show_menu() {
    menu_ui_apply_theme();
    ui_raw_keys = true;
    focus_screen(menu_scr);
    last_clock = -1;
    clock_tick(nullptr);
    lv_screen_load(menu_scr);
}

static void go_back() {
    lv_obj_t *old = lv_screen_active();
    show_menu();
    lv_obj_delete_async(old);   // free the app screen we just left
}

static lv_obj_t *make_back(lv_obj_t *scr) {
    lv_obj_t *back = lv_button_create(scr);
    lv_obj_set_style_bg_opa(back, LV_OPA_TRANSP, 0);
    lv_obj_set_style_shadow_width(back, 0, 0);
    lv_obj_set_style_outline_color(back, ACCENT, 0);
    lv_obj_set_style_outline_width(back, 0, 0);
    lv_obj_align(back, LV_ALIGN_TOP_RIGHT, -4, 2);
    lv_obj_t *l = lv_label_create(back);
    lv_label_set_text(l, "Back");
    lv_obj_set_style_text_color(l, theme_fg(), 0);
    return back;
}

// ---------- app grid (Games, Hacking tools) ----------
#define GRID_MAX CFG_MAX_ITEMS
static const int PER_PAGE = 3;

static const char *g_names[GRID_MAX];
static char g_ids[GRID_MAX][16];
static int g_n, g_sel, g_last, g_page;     // g_sel = -1 means Back is selected
static lv_obj_t *g_back, *g_cell[GRID_MAX], *g_btn[GRID_MAX], *g_arrow_r, *g_arrow_l;

static void open_by_id(const char *id);

static void grid_refresh() {
    g_page = (g_sel >= 0 ? g_sel : g_last) / PER_PAGE;
    for (int i = 0; i < g_n; i++) {
        if ((i / PER_PAGE) == g_page) lv_obj_remove_flag(g_cell[i], LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(g_cell[i], LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_outline_width(g_btn[i], i == g_sel ? 3 : 0, 0);
    }
    lv_obj_set_style_outline_width(g_back, g_sel < 0 ? 2 : 0, 0);

    if ((g_page + 1) * PER_PAGE < g_n) lv_obj_remove_flag(g_arrow_r, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(g_arrow_r, LV_OBJ_FLAG_HIDDEN);
    if (g_page > 0) lv_obj_remove_flag(g_arrow_l, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(g_arrow_l, LV_OBJ_FLAG_HIDDEN);
}

static void grid_key_ev(lv_event_t *e) {
    uint32_t k = lv_event_get_key(e);
    if (k == LV_KEY_UP) {
        if (g_sel >= 0) { g_last = g_sel; g_sel = -1; }       // jump to Back
    } else if (k == LV_KEY_DOWN) {
        if (g_sel < 0 && g_n > 0) g_sel = g_last;             // back to the apps
    } else if (k == LV_KEY_LEFT) {
        if (g_sel > 0) g_sel--;
    } else if (k == LV_KEY_RIGHT) {
        if (g_sel >= 0 && g_sel < g_n - 1) g_sel++;
    } else if (k == LV_KEY_ENTER) {
        if (g_sel < 0) { go_back(); return; }
        open_by_id(g_ids[g_sel]);
        return;
    }
    grid_refresh();
}

static void open_grid(const char *title, const IdList &list) {
    ui_raw_keys = true;
    g_n = 0;
    for (int i = 0; i < list.n && g_n < GRID_MAX; i++) {
        const char *nm = app_name(list.id[i]);
        if (nm) {
            strlcpy(g_ids[g_n], list.id[i], sizeof(g_ids[0]));
            g_names[g_n++] = nm;
        }
    }
    g_sel = g_n > 0 ? 0 : -1;
    g_last = 0;

    lv_obj_t *scr = new_screen();

    lv_obj_t *t = lv_label_create(scr);
    lv_label_set_text(t, title);
    lv_obj_set_style_text_font(t, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(t, theme_fg(), 0);
    lv_obj_align(t, LV_ALIGN_TOP_LEFT, 12, 8);

    g_back = make_back(scr);

    // apps sit in 3 fixed slots; only the highlight moves
    for (int i = 0; i < g_n; i++) {
        lv_obj_t *cell = lv_obj_create(scr);
        lv_obj_set_size(cell, 88, 96);
        lv_obj_set_pos(cell, 16 + (i % PER_PAGE) * 100, 40);
        lv_obj_set_style_bg_opa(cell, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(cell, 0, 0);
        lv_obj_set_style_pad_all(cell, 0, 0);
        lv_obj_remove_flag(cell, LV_OBJ_FLAG_SCROLLABLE);

        lv_obj_t *b = lv_button_create(cell);
        lv_obj_set_size(b, 68, 68);
        lv_obj_align(b, LV_ALIGN_TOP_MID, 0, 2);
        lv_obj_set_style_radius(b, 10, 0);
        lv_obj_set_style_bg_color(b, lv_color_hex(0xCBD2DB), 0);
        lv_obj_set_style_shadow_width(b, 0, 0);
        lv_obj_set_style_outline_color(b, ACCENT, 0);
        lv_obj_set_style_outline_pad(b, 2, 0);
        lv_obj_set_style_outline_width(b, 0, 0);

        lv_obj_t *l = lv_label_create(cell);
        lv_label_set_text(l, g_names[i]);
        lv_obj_set_style_text_color(l, theme_fg(), 0);
        lv_obj_align(l, LV_ALIGN_BOTTOM_MID, 0, 0);

        g_cell[i] = cell;
        g_btn[i] = b;
    }

    // arrows = more apps on another page
    g_arrow_r = lv_label_create(scr);
    lv_label_set_text(g_arrow_r, LV_SYMBOL_RIGHT);
    lv_obj_set_style_text_font(g_arrow_r, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(g_arrow_r, theme_fg(), 0);
    lv_obj_align(g_arrow_r, LV_ALIGN_BOTTOM_RIGHT, -14, -6);

    g_arrow_l = lv_label_create(scr);
    lv_label_set_text(g_arrow_l, LV_SYMBOL_LEFT);
    lv_obj_set_style_text_font(g_arrow_l, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(g_arrow_l, theme_fg(), 0);
    lv_obj_align(g_arrow_l, LV_ALIGN_BOTTOM_LEFT, 14, -6);

    grid_refresh();
    lv_obj_add_event_cb(scr, grid_key_ev, LV_EVENT_KEY, nullptr);
    focus_screen(scr);
    lv_screen_load(scr);
}

static void open_recorder() {
    ui_raw_keys = false;                       // recorder moves focus with PREV/NEXT
    lv_indev_wait_release(lv_indev_active());  // the Enter that opened it must not start recording
    lv_screen_load(recorder_ui_create(go_back));
}

static void open_settings() {
    ui_raw_keys = true;
    lv_screen_load(settings_ui_create(go_back));
}

// ---------- apps installed from the editor: a scrollable list of lines ----------
static lv_obj_t *cu_list;

static void custom_key_ev(lv_event_t *e) {
    uint32_t k = lv_event_get_key(e);
    if (k == LV_KEY_UP) lv_obj_scroll_by(cu_list, 0, 36, LV_ANIM_ON);
    else if (k == LV_KEY_DOWN) lv_obj_scroll_by(cu_list, 0, -36, LV_ANIM_ON);
    else if (k == LV_KEY_ENTER || k == LV_KEY_LEFT) go_back();
}

static void open_custom(const CustomApp &a) {
    ui_raw_keys = true;
    lv_obj_t *scr = new_screen();

    lv_obj_t *t = lv_label_create(scr);
    lv_label_set_text(t, a.name);
    lv_obj_set_style_text_font(t, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(t, theme_fg(), 0);
    lv_obj_align(t, LV_ALIGN_TOP_LEFT, 12, 8);

    lv_obj_t *hint = lv_label_create(scr);
    lv_label_set_text(hint, "Space = back");
    lv_obj_set_style_text_color(hint, theme_dim(), 0);
    lv_obj_align(hint, LV_ALIGN_TOP_RIGHT, -10, 12);

    cu_list = lv_obj_create(scr);
    lv_obj_set_size(cu_list, 296, 118);
    lv_obj_set_pos(cu_list, 12, 44);
    lv_obj_set_style_bg_opa(cu_list, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(cu_list, 0, 0);
    lv_obj_set_style_pad_all(cu_list, 0, 0);
    lv_obj_set_style_pad_row(cu_list, 8, 0);
    lv_obj_set_flex_flow(cu_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scrollbar_mode(cu_list, LV_SCROLLBAR_MODE_OFF);
    for (int i = 0; i < a.n; i++) {
        lv_obj_t *l = lv_label_create(cu_list);
        lv_label_set_text(l, a.line[i]);
        lv_obj_set_style_text_font(l, &lv_font_montserrat_20, 0);
        lv_obj_set_style_text_color(l, theme_fg(), 0);
    }

    lv_obj_add_event_cb(scr, custom_key_ev, LV_EVENT_KEY, nullptr);
    focus_screen(scr);
    lv_screen_load(scr);
}

// ---------- Sync: asks the app to copy the pet's files ----------
static lv_obj_t *sync_lbl = nullptr;
static lv_obj_t *sync_bar = nullptr;

void menu_ui_sync_status(const char *text) {
    if (sync_lbl) lv_label_set_text(sync_lbl, text);
}

void menu_ui_sync_bar(int percent) {
    if (sync_bar) lv_bar_set_value(sync_bar, constrain(percent, 0, 100), LV_ANIM_OFF);
}

static void sync_key_ev(lv_event_t *e) {
    if (lv_event_get_key(e) == LV_KEY_ENTER) go_back();
}

static void open_sync() {
    ui_raw_keys = true;
    lv_obj_t *scr = new_screen();

    lv_obj_t *t = lv_label_create(scr);
    lv_label_set_text(t, "Sync");
    lv_obj_set_style_text_font(t, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(t, theme_fg(), 0);
    lv_obj_align(t, LV_ALIGN_TOP_LEFT, 12, 8);

    lv_obj_t *back = make_back(scr);
    lv_obj_set_style_outline_width(back, 2, 0);

    sync_lbl = lv_label_create(scr);
    lv_obj_set_style_text_color(sync_lbl, theme_fg(), 0);
    lv_obj_align(sync_lbl, LV_ALIGN_CENTER, 0, 10);

    sync_bar = lv_bar_create(scr);
    lv_obj_set_size(sync_bar, 220, 10);
    lv_bar_set_range(sync_bar, 0, 100);
    lv_bar_set_value(sync_bar, 0, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(sync_bar, theme_box(), 0);
    lv_obj_set_style_bg_color(sync_bar, lv_color_hex(0x00C8FF), LV_PART_INDICATOR);
    lv_obj_align(sync_bar, LV_ALIGN_CENTER, 0, 40);
    lv_obj_add_event_cb(scr, [](lv_event_t *) { sync_lbl = nullptr; sync_bar = nullptr; ble_sync_leave(); }, LV_EVENT_DELETE, nullptr);

    lv_obj_add_event_cb(scr, sync_key_ev, LV_EVENT_KEY, nullptr);
    focus_screen(scr);
    lv_screen_load(scr);
    menu_ui_sync_status(ble_sync_request_files());
}

static void open_by_id(const char *id) {
    const CustomApp *custom = config_custom(id);
    if (custom) { open_custom(*custom); return; }
    if (!strcmp(id, "games")) open_grid("Games", g_cfg.games);
    else if (!strcmp(id, "hacking")) open_grid("Hacking tools", g_cfg.hacking);
    else if (!strcmp(id, "settings")) open_settings();
    else if (!strcmp(id, "recorder")) open_recorder();
    else if (!strcmp(id, "sync")) open_sync();
    else printf("%s not built yet\n", id);
}

// ---------- fan menu layout + animation ----------
static void layout() {
    for (int i = 0; i < n_menu; i++) {
        float k = (i * 100 - pos_x100) / 100.0f;   // distance from the selected item
        float ak = fabsf(k);
        float th = k * STEP_DEG * 3.14159265f / 180.0f;   // angle on the wheel

        // right end of the label sits on the circle
        float px = CX - R_IN * cosf(th);
        float py = CY + R_IN * sinf(th);
        lv_obj_set_pos(item_lbl[i], (int)(px - LBL_W), (int)(py - LBL_H / 2));

        // the text points at the centre of the wheel (LVGL angles are tenths of a degree)
        lv_obj_set_style_transform_rotation(item_lbl[i], (int32_t)(-k * STEP_DEG * 10.0f), 0);

        // the selected item is big, the others smaller and dimmer
        lv_obj_set_style_text_font(item_lbl[i], ak < 0.5f ? &lv_font_montserrat_28 : &lv_font_montserrat_20, 0);

        float m = 1.0f - ak;
        if (m < 0) m = 0;
        lv_obj_set_style_text_color(item_lbl[i],
            lv_color_mix(theme_fg(), theme_dim(), (uint8_t)(m * 255)), 0);

        float o = 255.0f - ak * 85.0f;
        if (o < 0) o = 0;
        lv_obj_set_style_text_opa(item_lbl[i], (lv_opa_t)o, 0);
    }
}

static void anim_exec(void *, int32_t v) {
    pos_x100 = v;
    layout();
}

static void select_index(int idx) {
    if (idx < 0) idx = 0;
    if (idx > n_menu - 1) idx = n_menu - 1;
    if (idx == sel_idx) return;
    sel_idx = idx;

    lv_anim_delete(menu_scr, anim_exec);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, menu_scr);
    lv_anim_set_exec_cb(&a, anim_exec);
    lv_anim_set_values(&a, pos_x100, idx * 100);
    lv_anim_set_duration(&a, 160);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_start(&a);
}

static void menu_key_ev(lv_event_t *e) {
    uint32_t k = lv_event_get_key(e);
    if (k == LV_KEY_UP || k == LV_KEY_LEFT) select_index(sel_idx - 1);
    else if (k == LV_KEY_DOWN || k == LV_KEY_RIGHT) select_index(sel_idx + 1);
    else if (k == LV_KEY_ENTER) open_by_id(menu_id[sel_idx]);
}

// ---------- build the menu from g_cfg ----------
static void add_item(const char *id, const char *name) {
    if (n_menu >= CFG_MAX_ITEMS) return;
    strlcpy(menu_id[n_menu], id, sizeof(menu_id[0]));

    lv_obj_t *l = lv_label_create(menu_scr);
    lv_label_set_text(l, name);
    lv_obj_set_size(l, LBL_W, LBL_H);
    lv_label_set_long_mode(l, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_style_transform_pivot_x(l, LBL_W, 0);      // rotate around the right end
    lv_obj_set_style_transform_pivot_y(l, LBL_H / 2, 0);
    item_lbl[n_menu++] = l;
}

static void menu_build() {
    lv_anim_delete(menu_scr, anim_exec);
    for (int i = 0; i < n_menu; i++) lv_obj_delete(item_lbl[i]);
    n_menu = 0;

    for (int i = 0; i < g_cfg.menu.n; i++) {
        const char *nm = app_name(g_cfg.menu.id[i]);
        if (nm) add_item(g_cfg.menu.id[i], nm);           // unknown ids are skipped
    }
    if (n_menu == 0) add_item("settings", "Settings");    // never leave the menu empty

    sel_idx = 0;
    pos_x100 = 0;
    layout();
}

void menu_ui_reload() {
    if (!menu_scr) return;
    menu_ui_apply_theme();
    menu_build();
}

void menu_ui_init() {
    menu_scr = new_screen();

    // clock + battery
    clock_lbl = lv_label_create(menu_scr);
    lv_obj_set_style_text_font(clock_lbl, &lv_font_montserrat_20, 0);
    lv_obj_align(clock_lbl, LV_ALIGN_TOP_LEFT, 12, 8);

    date_lbl = lv_label_create(menu_scr);    // "Tue, 8" under the time
    lv_obj_align(date_lbl, LV_ALIGN_TOP_LEFT, 12, 32);

    bat_lbl = lv_label_create(menu_scr);
    lv_label_set_text(bat_lbl, LV_SYMBOL_BATTERY_FULL);
    lv_obj_set_style_text_color(bat_lbl, lv_color_hex(0x4CD964), 0);
    lv_obj_align(bat_lbl, LV_ALIGN_TOP_LEFT, 12, 52);

    menu_ui_apply_theme();
    menu_build();

    lv_obj_add_event_cb(menu_scr, menu_key_ev, LV_EVENT_KEY, nullptr);
    lv_timer_create(clock_tick, 1000, nullptr);
    show_menu();
}
