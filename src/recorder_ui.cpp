#include "recorder_ui.h"
#include <stdio.h>

enum RecState { REC_IDLE, REC_RECORDING, REC_PAUSED };

static RecState state = REC_IDLE;
static uint32_t elapsed_ms = 0;
static uint32_t last_tick = 0;
static void (*back_cb)() = nullptr;
static lv_obj_t *lbl_main = nullptr;

// ---- weak backend stubs (replace later) ----
__attribute__((weak)) void rec_start()   { printf("rec_start\n"); }
__attribute__((weak)) void rec_pause()   { printf("rec_pause\n"); }
__attribute__((weak)) void rec_resume()  { printf("rec_resume\n"); }
__attribute__((weak)) void rec_save()    { printf("rec_save %lu ms\n", (unsigned long)elapsed_ms); }
__attribute__((weak)) void rec_discard() { printf("rec_discard\n"); }

// ---- UI state ----
static void refresh() {
    if (state == REC_IDLE) {
        lv_label_set_text(lbl_main, LV_SYMBOL_PLAY);
    } else if (state == REC_PAUSED) {
        lv_label_set_text(lbl_main, "resume");
    } else {
        uint32_t s = elapsed_ms / 1000;
        lv_label_set_text_fmt(lbl_main, "%lu:%02lu", (unsigned long)(s / 60), (unsigned long)(s % 60));
    }
}

static void reset() {
    state = REC_IDLE;
    elapsed_ms = 0;
    refresh();
}

static void tick_cb(lv_timer_t *) {
    uint32_t now = lv_tick_get();
    if (state == REC_RECORDING) {
        elapsed_ms += now - last_tick;
        refresh();
    }
    last_tick = now;
}

// ---- events ----
static void main_cb(lv_event_t *) {
    last_tick = lv_tick_get();
    if (state == REC_IDLE)           { rec_start();  state = REC_RECORDING; }
    else if (state == REC_RECORDING) { rec_pause();  state = REC_PAUSED; }
    else                             { rec_resume(); state = REC_RECORDING; }
    refresh();
}

static void discard_cb(lv_event_t *) {
    if (state != REC_IDLE) rec_discard();
    reset();
}

static void save_cb(lv_event_t *) {
    if (state != REC_IDLE && elapsed_ms > 0) rec_save();
    reset();
}

static void back_btn_cb(lv_event_t *) {
    // leaving mid-recording saves it so nothing is lost
    if (state != REC_IDLE && elapsed_ms > 0) rec_save();
    reset();
    if (back_cb) back_cb();
}

// ---- builders ----
static lv_obj_t *make_circle(lv_obj_t *parent, int size, const char *text,
                             const lv_font_t *font, lv_event_cb_t cb) {
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_set_size(b, size, size);
    lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(b, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    // focus ring for encoder navigation
    lv_obj_set_style_outline_width(b, 3, LV_STATE_FOCUSED);
    lv_obj_set_style_outline_color(b, lv_color_hex(0x00C8FF), LV_STATE_FOCUSED);
    lv_obj_set_style_outline_pad(b, 2, LV_STATE_FOCUSED);
    lv_obj_t *l = lv_label_create(b);
    lv_label_set_text(l, text);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_black(), 0);
    lv_obj_center(l);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, nullptr);
    return b;
}

lv_obj_t *recorder_ui_create(void (*on_back)()) {
    back_cb = on_back;
    reset();

    lv_obj_t *scr = lv_obj_create(nullptr);
    lv_obj_set_style_bg_color(scr, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    // title
    lv_obj_t *title = lv_label_create(scr);
    lv_label_set_text(title, "Recorder");
    lv_obj_set_style_text_font(title, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(title, lv_color_white(), 0);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 12, 8);

    // back (text button, top right)
    lv_obj_t *back = lv_button_create(scr);
    lv_obj_set_style_bg_opa(back, LV_OPA_TRANSP, 0);
    lv_obj_set_style_shadow_width(back, 0, 0);
    lv_obj_set_style_outline_width(back, 2, LV_STATE_FOCUSED);
    lv_obj_set_style_outline_color(back, lv_color_hex(0x00C8FF), LV_STATE_FOCUSED);
    lv_obj_align(back, LV_ALIGN_TOP_RIGHT, -4, 2);
    lv_obj_t *bl = lv_label_create(back);
    lv_label_set_text(bl, "Back");
    lv_obj_set_style_text_color(bl, lv_color_white(), 0);
    lv_obj_add_event_cb(back, back_btn_cb, LV_EVENT_CLICKED, nullptr);

    // controls
    lv_obj_t *b_x    = make_circle(scr, 52, LV_SYMBOL_CLOSE, &lv_font_montserrat_20, discard_cb);
    lv_obj_t *b_main = make_circle(scr, 84, LV_SYMBOL_PLAY,  &lv_font_montserrat_20, main_cb);
    lv_obj_t *b_ok   = make_circle(scr, 52, LV_SYMBOL_OK,    &lv_font_montserrat_20, save_cb);
    lbl_main = lv_obj_get_child(b_main, 0);

    lv_obj_align(b_main, LV_ALIGN_BOTTOM_MID, 0, -14);
    lv_obj_align(b_x,    LV_ALIGN_BOTTOM_MID, -100, -14);
    lv_obj_align(b_ok,   LV_ALIGN_BOTTOM_MID, 100, -14);

    // encoder navigation order: Back -> X -> main -> check
    lv_group_t *g = lv_group_get_default();
    if (g) {
        lv_group_remove_all_objs(g);
        lv_group_add_obj(g, back);
        lv_group_add_obj(g, b_x);
        lv_group_add_obj(g, b_main);
        lv_group_add_obj(g, b_ok);
        lv_group_focus_obj(b_main);
    }

    last_tick = lv_tick_get();
    lv_timer_create(tick_cb, 200, nullptr);
    refresh();
    return scr;
}
