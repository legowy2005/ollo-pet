// INMP441 microphone -> WAV file on the external flash.
#include <Arduino.h>
#include <driver/i2s.h>
#include "recorder_ui.h"
#include "storage.h"
#include "pins.h"

#define MIC_PORT  I2S_NUM_0
#define MIC_SHIFT 14          // lower number = louder (16 = no extra gain)

static RecWriter rec;
static bool active = false, paused = false;
static uint32_t last_flush = 0, skip = 0;
static int peak = 0;

static bool mic_start() {
    i2s_config_t cfg = {};
    cfg.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_RX);
    cfg.sample_rate = REC_SAMPLE_RATE;
    cfg.bits_per_sample = I2S_BITS_PER_SAMPLE_32BIT;
    cfg.channel_format = I2S_CHANNEL_FMT_ONLY_LEFT;   // INMP441 L/R pin -> GND
    cfg.communication_format = I2S_COMM_FORMAT_STAND_I2S;
    cfg.dma_buf_count = 16;                           // ~0.5 s, rides out slow flash writes
    cfg.dma_buf_len = 512;

    i2s_pin_config_t pins = {};
    pins.mck_io_num = I2S_PIN_NO_CHANGE;
    pins.bck_io_num = PIN_MIC_SCK;
    pins.ws_io_num = PIN_MIC_WS;
    pins.data_out_num = I2S_PIN_NO_CHANGE;
    pins.data_in_num = PIN_MIC_SD;

    if (i2s_driver_install(MIC_PORT, &cfg, 0, nullptr) != ESP_OK) return false;
    if (i2s_set_pin(MIC_PORT, &pins) != ESP_OK) { i2s_driver_uninstall(MIC_PORT); return false; }
    return true;
}

static void stop() {
    active = false;
    i2s_driver_uninstall(MIC_PORT);
}

bool rec_start() {
    if (active) return true;
    if (!mic_start()) { Serial.println("[rec] mic init failed"); return false; }
    if (!rec.begin()) { Serial.println("[rec] no flash / full"); i2s_driver_uninstall(MIC_PORT); return false; }
    active = true;
    paused = false;
    peak = 0;
    skip = REC_SAMPLE_RATE / 10;     // drop the mic's start-up noise
    last_flush = millis();
    return true;
}

void rec_pause()  { paused = true; }
void rec_resume() { paused = false; }

void rec_save() {
    if (!active) return;
    stop();
    rec.end();
    Serial.printf("[rec] saved %s, peak %d\n", rec.path(), peak);   // peak 0 = check mic wiring
}

void rec_discard() {
    if (!active) return;
    stop();
    rec.abort();
}

bool rec_is_active() { return active; }

void rec_poll() {
    if (!active) return;
    static int32_t in[512];
    static int16_t out[512];
    for (int round = 0; round < 16; round++) {
        size_t got = 0;
        i2s_read(MIC_PORT, in, sizeof(in), &got, 0);
        int n = got / sizeof(int32_t);
        if (n == 0) break;
        if (paused) continue;                // keep draining, store nothing
        int m = 0;
        for (int i = 0; i < n; i++) {
            if (skip) { skip--; continue; }
            int32_t v = constrain(in[i] >> MIC_SHIFT, -32768, 32767);
            if (abs(v) > peak) peak = abs(v);
            out[m++] = (int16_t)v;
        }
        if (rec.write((uint8_t *)out, m * 2) != (size_t)(m * 2)) {   // flash full
            rec_save();
            return;
        }
    }
    if (millis() - last_flush > 5000) { rec.flush(); last_flush = millis(); }   // power-cut safety
}
