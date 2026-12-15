#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <lvgl.h>
#include "recorder_ui.h"
#include "menu_ui.h"
#include "app_config.h"
#include "ble_sync.h"
#include "storage.h"
#include "pins.h"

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
            cfg.pin_sclk = PIN_TFT_SCLK;
            cfg.pin_mosi = PIN_TFT_MOSI;
            cfg.pin_miso = -1;
            cfg.pin_dc = PIN_TFT_DC;
            _bus.config(cfg);
            _panel.setBus(&_bus);
        }
        {
            auto cfg = _panel.config();
            cfg.pin_cs = PIN_TFT_CS;
            cfg.pin_rst = PIN_TFT_RST;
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
            cfg.pin_bl = PIN_TFT_BL;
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

static portMUX_TYPE q_mux = portMUX_INITIALIZER_UNLOCKED;   // buttons push from their own task
static void q_push(uint32_t k) {
    // menu, app grids and settings read raw directions; the recorder uses focus keys
    if (!ui_raw_keys) {
    if (k == LV_KEY_UP || k == LV_KEY_LEFT) k = LV_KEY_PREV;
    else if (k == LV_KEY_DOWN || k == LV_KEY_RIGHT) k = LV_KEY_NEXT;
    } 
    portENTER_CRITICAL(&q_mux);
    int next = (q_tail + 1) % QSIZE;
    if (next != q_head) { keyq[q_tail] = k; q_tail = next; }
    portEXIT_CRITICAL(&q_mux);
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
            else if (c == 'i' || c == 'I') storage_print_report();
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

// ---------- Hardware input: buttons + rotary encoder ----------
// Buttons use the ESP32's internal pull-ups, so wire each one between its pin and GND.
// Button 1 = Right, Button 2 = Left. Encoder: clockwise = Right, counter-clockwise = Left.
struct Btn { uint8_t pin; uint32_t key; bool stable; bool last_raw; uint32_t t; bool waiting; uint32_t pressed_at; };
static Btn btns[] = {
    { PIN_BTN1, LV_KEY_RIGHT, true, true, 0 },
    { PIN_BTN2, LV_KEY_LEFT,  true, true, 0 },
};

static void poll_buttons() {
    uint32_t now = millis();
    for (auto &b : btns) {
        bool raw = digitalRead(b.pin);
        if (raw != b.last_raw) { b.last_raw = raw; b.t = now; }
        if (raw != b.stable && now - b.t >= BUTTON_DEBOUNCE_MS) {
            b.stable = raw;
            if (!raw) {                       // pressed (pin pulled to GND)
                if (b.waiting) {              // second press = select
                    b.waiting = false;
                    q_push(LV_KEY_ENTER);
                } else {
                    for (auto &o : btns)      // other button's single press goes first
                        if (o.waiting) { o.waiting = false; q_push(o.key); }
                    b.waiting = true;
                    b.pressed_at = now;
                }
            }
        }
        if (b.waiting && now - b.pressed_at >= DOUBLE_PRESS_MS) {   // it was a single press
            b.waiting = false;
            q_push(b.key);
        }
    }
}

// Own task, so presses are still caught while the main loop is busy writing audio.
static void button_task(void *) {
    for (;;) { poll_buttons(); vTaskDelay(pdMS_TO_TICKS(5)); }
}

static void buttons_init() {
    for (auto &b : btns) pinMode(b.pin, INPUT_PULLUP);
    xTaskCreatePinnedToCore(button_task, "buttons", 3072, nullptr, 3, nullptr, 1);
}

#if ENCODER_ENABLED
static volatile int8_t enc_acc = 0;           // accumulated quadrature steps
static volatile int8_t enc_clicks = 0;        // finished clicks waiting to be read
static volatile uint8_t enc_state = 0;

static void IRAM_ATTR enc_isr() {
    static const int8_t T[16] = { 0,-1,1,0, 1,0,0,-1, -1,0,0,1, 0,1,-1,0 };
    uint8_t cur = (digitalRead(PIN_ENC_A) << 1) | digitalRead(PIN_ENC_B);
    enc_acc += T[((enc_state << 2) | cur) & 0x0F];
    enc_state = cur;
    if (enc_acc >= ENCODER_STEPS_PER_CLICK)       { enc_acc = 0; enc_clicks++; }
    else if (enc_acc <= -ENCODER_STEPS_PER_CLICK) { enc_acc = 0; enc_clicks--; }
}

static void encoder_init() {
    pinMode(PIN_ENC_A, INPUT_PULLUP);
    pinMode(PIN_ENC_B, INPUT_PULLUP);
    enc_state = (digitalRead(PIN_ENC_A) << 1) | digitalRead(PIN_ENC_B);
    attachInterrupt(digitalPinToInterrupt(PIN_ENC_A), enc_isr, CHANGE);
    attachInterrupt(digitalPinToInterrupt(PIN_ENC_B), enc_isr, CHANGE);
}

static void poll_encoder() {
    noInterrupts();
    int8_t n = enc_clicks;
    enc_clicks = 0;
    interrupts();
    if (ENCODER_REVERSE) n = -n;
    while (n > 0) { q_push(LV_KEY_RIGHT); n--; }
    while (n < 0) { q_push(LV_KEY_LEFT);  n++; }
}
#else
static void encoder_init() {}
static void poll_encoder() {}
#endif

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
    buttons_init();
    encoder_init();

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

    storage_init();   // must run before config_load()
    config_load();
    menu_ui_init();   // boot into the main menu
    ble_sync_init();  // let the editor app connect over Bluetooth
}

void loop() {
    poll_serial();   // keyboard (kept as a backup)
    poll_encoder();
    ble_sync_poll();
    rec_poll();
    lv_timer_handler();
    delay(5);
}