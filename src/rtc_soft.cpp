#include "rtc_soft.h"
#include <Arduino.h>

static uint32_t base_sec = 12 * 3600;   // seconds since midnight at base_ms (default 12:00)
static uint32_t base_ms = 0;

static uint32_t now_sec() {
    return (base_sec + (millis() - base_ms) / 1000) % 86400;
}

void rtc_set(int hour, int minute) {
    base_sec = (uint32_t)hour * 3600 + (uint32_t)minute * 60;
    base_ms = millis();
}

int rtc_hour()   { return now_sec() / 3600; }
int rtc_minute() { return (now_sec() % 3600) / 60; }
