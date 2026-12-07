#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <lvgl.h>
#include "recorder_ui.h"
#include "menu_ui.h"
#include "app_config.h"
#include "ble_sync.h"

// ---------- Display (ST7789 172x320) ----------
class LGFX : public lgfx::LGFX_Device {
    lgfx::Panel_ST7789 _panel;
    lgfx::Bus_SPI _bus;
    lgfx::Light_PWM _light;

public:
    LGFX() {
        {
            auto cfg = _bus.config();
            cfg.spi_host = SPI2_HOST;
            cfg.spi_mode = 0;
            cfg.freq_write = 40000000;
            cfg.freq_read = 16000000;
            cfg.spi_3wire = true;
            cfg.use_lock = true;
            cfg.dma_channel = SPI_DMA_CH_AUTO;
            cfg.pin_sclk = 13;
            cfg.pin_mosi = 12;
            cfg.pin_miso = -1;
            cfg.pin_dc = 10;
            _bus.config(cfg);
            _panel.setBus(&_bus);
        }
        {
            auto cfg = _panel.config();
            cfg.pin_cs = 9;
            cfg.pin_rst = 11;
            cfg.pin_busy = -1;
            cfg.panel_width = 172;
            cfg.panel_height = 320;
            cfg.offset_x = 34;
            cfg.offset_y = 0;
            cfg.offset_rotation = 0;
            cfg.readable = false;
            cfg.invert = true;
            cfg.rgb_order = false;
            cfg.dlen_16bit = false;
            cfg.bus_shared = false;
            _panel.config(cfg);
        }
        {
            auto cfg = _light.config();
            cfg.pin_bl = 8;
            cfg.invert = false;
            cfg.freq = 44100;
            cfg.pwm_channel = 7;
            _light.config(cfg);
            _panel.setLight(&_light);
        }
        setPanel(&_panel);
    }
};

static LGFX tft;
static const int SCR_W = 320;
static const int SCR_H = 172;
static uint8_t draw_buf[SCR_W * 20 * 2] __attribute__((aligned(4)));

static void flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map) {
    int w = area->x2 - area->x1 + 1;
    int h = area->y2 - area->y1 + 1;
    tft.startWrite();
    tft.setAddrWindow(area->x1, area->y1, w, h);
    tft.writePixels((lgfx::rgb565_t *)px_map, w * h);
    tft.endWrite();
    lv_display_flush_ready(disp);
}

// ---------- Keyboard input over Serial ----------
// Arrows / WASD = navigate, Space = select.
// Click inside the PlatformIO serial monitor and type.
static const int QSIZE = 16;
static uint32_t keyq[QSIZE];
static int q_head = 0, q_tail = 0;
static bool key_down_sent = false;

static void q_push(uint32_t k) {
    // menu, app grids and settings read raw directions; the recorder uses focus keys
    if (!ui_raw_keys) {
    if (k == LV_KEY_UP || k == LV_KEY_LEFT) k = LV_KEY_PREV;
    else if (k == LV_KEY_DOWN || k == LV_KEY_RIGHT) k = LV_KEY_NEXT;
    } 
    int next = (q_tail + 1) % QSIZE;
    if (next != q_head) { keyq[q_tail] = k; q_tail = next; }
}

static void poll_serial() {
    static int esc_state = 0;
    static String json_buf;
    static bool json_mode = false;
    while (Serial.available()) {
        char c = Serial.read();
        if (json_mode) {
            if (c == '\n' || c == '\r') {
                json_mode = false;
                if (config_apply_json(json_buf.c_str())) { menu_ui_reload(); Serial.println("config saved"); }
                else Serial.println("config error");
            } else json_buf += c;
            continue;
        }
        if (esc_state == 0) {
            if (c == '{') { json_mode = true; json_buf = "{"; continue; }
            if (c == 27) { esc_state = 1; continue; }
            if (c == ' ') q_push(LV_KEY_ENTER);
            else if (c == 'w' || c == 'W') q_push(LV_KEY_UP);
            else if (c == 's' || c == 'S') q_push(LV_KEY_DOWN);
            else if (c == 'a' || c == 'A') q_push(LV_KEY_LEFT);
            else if (c == 'd' || c == 'D') q_push(LV_KEY_RIGHT);
        } else if (esc_state == 1) {
            esc_state = (c == '[' || c == 'O') ? 2 : 0;
        } else {
            if (c == 'A') q_push(LV_KEY_UP);
            else if (c == 'B') q_push(LV_KEY_DOWN);
            else if (c == 'C') q_push(LV_KEY_RIGHT);
            else if (c == 'D') q_push(LV_KEY_LEFT);
            esc_state = 0;
        }
    }
}

static void keypad_read_cb(lv_indev_t *, lv_indev_data_t *data) {
    if (q_head == q_tail) {
        data->state = LV_INDEV_STATE_RELEASED;
        return;
    }
    data->key = keyq[q_head];
    if (!key_down_sent) {
        data->state = LV_INDEV_STATE_PRESSED;
        key_down_sent = true;
    } else {
        data->state = LV_INDEV_STATE_RELEASED;
        key_down_sent = false;
        q_head = (q_head + 1) % QSIZE;
    }
}

// ---------- Setup / loop ----------
void setup() {
    Serial.begin(115200);

    tft.init();
    tft.setRotation(1);   // landscape 320x172
    tft.setBrightness(255);
    tft.fillScreen(TFT_BLACK);

    lv_init();
    lv_tick_set_cb([]() -> uint32_t { return millis(); });

    lv_display_t *disp = lv_display_create(SCR_W, SCR_H);
    lv_display_set_flush_cb(disp, flush_cb);
    lv_display_set_buffers(disp, draw_buf, nullptr, sizeof(draw_buf),
                           LV_DISPLAY_RENDER_MODE_PARTIAL);

    lv_indev_t *kb = lv_indev_create();
    lv_indev_set_type(kb, LV_INDEV_TYPE_KEYPAD);
    lv_indev_set_read_cb(kb, keypad_read_cb);

    lv_group_t *g = lv_group_create();
    lv_group_set_default(g);
    lv_indev_set_group(kb, g);

    config_load();
    menu_ui_init();   // boot into the main menu
    ble_sync_init();  // let the editor app connect over Bluetooth
}

void loop() {
    poll_serial();
    ble_sync_poll();
    lv_timer_handler();
    delay(5);
}