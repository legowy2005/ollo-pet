#pragma once
#include <lvgl.h>
#include "app_config.h"

// Dark / light colours, chosen in Settings > Themes (g_cfg.theme).
static inline bool theme_light() { return g_cfg.theme == 1; }
static inline lv_color_t theme_bg()  { return theme_light() ? lv_color_hex(0xF2F2F2) : lv_color_black(); }
static inline lv_color_t theme_fg()  { return theme_light() ? lv_color_hex(0x111111) : lv_color_white(); }
static inline lv_color_t theme_dim() { return theme_light() ? lv_color_hex(0x7A7A7A) : lv_color_hex(0x8A8A8A); }
static inline lv_color_t theme_box() { return theme_light() ? lv_color_hex(0xDADADA) : lv_color_hex(0x1E1E1E); }
