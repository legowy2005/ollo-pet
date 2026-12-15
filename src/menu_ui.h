#pragma once
#include <lvgl.h>

// true while the current screen reads raw UP/DOWN/LEFT/RIGHT keys
// (main menu, app grids, settings). false in the Recorder, which
// moves focus with PREV/NEXT.
extern bool ui_raw_keys;

// Builds the main menu and shows it. Call once after LVGL + input are ready.
void menu_ui_init();

// Rebuild the main menu after g_cfg changed.
void menu_ui_reload();

// Recolour the main menu after the theme changed.
void menu_ui_apply_theme();

// Text on the Sync screen (ignored if it is not open).
void menu_ui_sync_status(const char *text);

// Progress bar on the Sync screen, 0..100 (ignored if it is not open).
void menu_ui_sync_bar(int percent);

// App catalog (every app the firmware knows about). Used by ble_sync.
int menu_ui_app_count();
const char *menu_ui_app_id(int i);
const char *menu_ui_app_name(int i);
bool menu_ui_app_is_folder(int i);
