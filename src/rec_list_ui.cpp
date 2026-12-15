#include "rec_list_ui.h"
#include "storage.h"
#include "theme.h"
#include <lvgl.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#define ACCENT lv_color_hex(0x00C8FF)
#define MAX_REC 64
#define ROWS 4

struct RecInfo { char file[40]; unsigned idx; unsigned long epoch, bytes; };

static RecInfo recs[MAX_REC];
static int n_rec, sel, cur, d_sel;       // sel: 0 = Back, 1.. = recording
static bool show_detail, confirm;
static lv_obj_t *scr, *prev_scr;

static void scan() {
    n_rec = 0;
    if (!storage_ext_ready()) return;
    File root = recFS.open("/");
    if (!root) return;
    for (File f = root.openNextFile(); f; f = root.openNextFile()) {
        const char *nm = f.name();
        const char *slash = strrchr(nm, '/');
        if (slash) nm = slash + 1;
        RecInfo r = {};
        if (sscanf(nm, "rec_%u_%lu", &r.idx, &r.epoch) < 1) continue;
        strlcpy(r.file, nm, sizeof(r.file));
        r.bytes = f.size();
        // keep the list sorted, newest first
        int i = 0;
        while (i < n_rec && recs[i].idx > r.idx) i++;
        if (i >= MAX_REC) continue;
        if (n_rec < MAX_REC) n_rec++;
        for (int j = n_rec - 1; j > i; j--) recs[j] = recs[j - 1];
        recs[i] = r;
    }
}

static lv_obj_t *text(const char *s, lv_align_t align, int x, int y, lv_color_t color, bool selected) {
    lv_obj_t *l = lv_label_create(scr);
    lv_label_set_text(l, s);
    lv_obj_set_style_text_color(l, color, 0);
    lv_obj_set_style_outline_color(l, ACCENT, 0);
    lv_obj_set_style_outline_width(l, selected ? 2 : 0, 0);
    lv_obj_set_style_outline_pad(l, 3, 0);
    lv_obj_set_style_radius(l, 4, 0);
    lv_obj_align(l, align, x, y);
    return l;
}

static void length_str(const RecInfo &r, char *out, size_t n) {
    unsigned long s = r.bytes > 44 ? (r.bytes - 44) / (REC_SAMPLE_RATE * 2) : 0;
    snprintf(out, n, "%lu:%02lu", s / 60, s % 60);
}

static void draw() {
    lv_obj_clean(scr);
    char buf[64], len[16];
    text(show_detail ? "Recording" : "Recordings", LV_ALIGN_TOP_LEFT, 12, 10, theme_fg(), false);
    text("Back", LV_ALIGN_TOP_RIGHT, -12, 10, theme_fg(), show_detail ? d_sel == 0 : sel == 0);

    if (show_detail) {
        const RecInfo &r = recs[cur];
        char date[32] = "unknown";
        if (r.epoch) {
            time_t t = r.epoch;
            struct tm tm;
            gmtime_r(&t, &tm);
            strftime(date, sizeof(date), "%d %b %Y  %H:%M", &tm);
        }
        length_str(r, len, sizeof(len));
        snprintf(buf, sizeof(buf), "Recording #%u", r.idx);
        text(buf, LV_ALIGN_TOP_LEFT, 12, 40, theme_fg(), false);
        snprintf(buf, sizeof(buf), "Date: %s", date);
        text(buf, LV_ALIGN_TOP_LEFT, 12, 62, theme_dim(), false);
        snprintf(buf, sizeof(buf), "Length: %s", len);
        text(buf, LV_ALIGN_TOP_LEFT, 12, 84, theme_dim(), false);
        snprintf(buf, sizeof(buf), "Size: %lu KB", (r.bytes + 1023) / 1024);
        text(buf, LV_ALIGN_TOP_LEFT, 12, 106, theme_dim(), false);
        text(confirm ? "Press again to delete" : "Delete", LV_ALIGN_BOTTOM_MID, 0, -12,
             lv_color_hex(0xFF4040), d_sel == 1);
        return;
    }

    if (n_rec == 0) {
        text(storage_ext_ready() ? "No recordings yet" : "External flash not found",
             LV_ALIGN_CENTER, 0, 0, theme_dim(), false);
        return;
    }
    int first = sel > ROWS ? sel - ROWS : 0;
    for (int i = first; i < n_rec && i < first + ROWS; i++) {
        length_str(recs[i], len, sizeof(len));
        snprintf(buf, sizeof(buf), "Recording #%u     %s", recs[i].idx, len);
        text(buf, LV_ALIGN_TOP_LEFT, 20, 42 + (i - first) * 30, theme_fg(), sel == i + 1);
    }
}

static void close_list() {
    lv_group_t *g = lv_group_get_default();
    lv_group_remove_all_objs(g);
    lv_group_add_obj(g, prev_scr);
    lv_group_focus_obj(prev_scr);
    lv_screen_load(prev_scr);
    lv_obj_delete_async(scr);
}

static void key_ev(lv_event_t *e) {
    uint32_t k = lv_event_get_key(e);
    bool prev = k == LV_KEY_LEFT || k == LV_KEY_UP;
    bool next = k == LV_KEY_RIGHT || k == LV_KEY_DOWN;

    if (show_detail) {
        if (prev) { d_sel = 0; confirm = false; }
        else if (next) d_sel = 1;
        else if (k == LV_KEY_ENTER) {
            if (d_sel == 0) show_detail = false;
            else if (!confirm) confirm = true;
            else {
                recFS.remove(String("/") + recs[cur].file);
                scan();
                if (sel > n_rec) sel = n_rec;
                show_detail = false;
            }
        }
    } else {
        if (prev && sel > 0) sel--;
        else if (next && sel < n_rec) sel++;
        else if (k == LV_KEY_ENTER) {
            if (sel == 0) { close_list(); return; }
            cur = sel - 1;
            show_detail = true;
            confirm = false;
            d_sel = 0;
        }
    }
    draw();
}

void rec_list_open() {
    prev_scr = lv_screen_active();
    scan();
    sel = n_rec ? 1 : 0;
    show_detail = false;

    scr = lv_obj_create(nullptr);
    lv_obj_set_style_bg_color(scr, theme_bg(), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLL_WITH_ARROW);
    draw();
    lv_obj_add_event_cb(scr, key_ev, LV_EVENT_KEY, nullptr);

    lv_group_t *g = lv_group_get_default();
    lv_group_remove_all_objs(g);
    lv_group_add_obj(g, scr);
    lv_group_focus_obj(scr);
    lv_screen_load(scr);
}
