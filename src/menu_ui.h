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
