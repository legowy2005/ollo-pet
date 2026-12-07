#pragma once
#include <lvgl.h>

// Settings screen (set the clock). on_back is called when Back is selected.
lv_obj_t *settings_ui_create(void (*on_back)());
