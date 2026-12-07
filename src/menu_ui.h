#pragma once
#include <lvgl.h>

// true while the main menu is showing (roller uses UP/DOWN keys),
// false inside apps (focus uses PREV/NEXT keys)
extern bool ui_menu_mode;

// Builds the main menu and shows it. Call once after LVGL + input are ready.
void menu_ui_init();
