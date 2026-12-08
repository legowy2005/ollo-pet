#pragma once
#include <lvgl.h>

// Settings: a small menu (Clock, Themes). on_back is called when Back is chosen on the first page.
lv_obj_t *settings_ui_create(void (*on_back)());
