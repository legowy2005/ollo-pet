#pragma once
#include <lvgl.h>

// Create the Recorder screen. on_back is called when "Back" is pressed.
// Returns the screen; load it with lv_screen_load(...).
lv_obj_t *recorder_ui_create(void (*on_back)());

// Audio backend (rec_audio.cpp)
bool rec_start();
void rec_pause();
void rec_resume();
void rec_save();
void rec_discard();
bool rec_is_active();
void rec_poll();    // call from loop()
