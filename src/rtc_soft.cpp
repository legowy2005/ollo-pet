#include "rtc_soft.h"
#include <Arduino.h>
#include <string.h>

static uint32_t base_epoch = 0;   // local seconds since 1970 at base_ms
static uint32_t base_ms = 0;
static bool inited = false;

static int64_t days_from_civil(int y, int m, int d) {
    y -= m <= 2;
    int era = (y >= 0 ? y : y - 399) / 400;
    int yoe = y - era * 400;
    int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return (int64_t)era * 146097 + doe - 719468;
}

static void civil_from_days(int64_t z, int &y, int &m, int &d) {
    z += 719468;
    int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    int doe = (int)(z - era * 146097);
    int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    y = yoe + (int)era * 400;
    int doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    int mp = (5 * doy + 2) / 153;
    d = doy - (153 * mp + 2) / 5 + 1;
    m = mp + (mp < 10 ? 3 : -9);
    y += m <= 2;
}

// __DATE__ = "Dec  8 2026", __TIME__ = "13:00:00"
static uint32_t build_epoch() {
    static const char *mon = "JanFebMarAprMayJunJulAugSepOctNovDec";
    char mm[4] = {__DATE__[0], __DATE__[1], __DATE__[2], 0};
    int m = (int)((strstr(mon, mm) - mon) / 3) + 1;
    int d = atoi(__DATE__ + 4);
    int y = atoi(__DATE__ + 7);
    int hh = atoi(__TIME__), mi = atoi(__TIME__ + 3), ss = atoi(__TIME__ + 6);
    return (uint32_t)(days_from_civil(y, m, d) * 86400 + hh * 3600 + mi * 60 + ss);
}

static uint32_t now_epoch() {
    if (!inited) { base_epoch = build_epoch(); base_ms = millis(); inited = true; }
    return base_epoch + (millis() - base_ms) / 1000;
}

void rtc_set_epoch(unsigned long local) {
    base_epoch = local;
    base_ms = millis();
    inited = true;
}

void rtc_set(int hour, int minute) {
    uint32_t day = now_epoch() / 86400;
    rtc_set_epoch(day * 86400UL + (uint32_t)hour * 3600 + (uint32_t)minute * 60);
}

unsigned long rtc_epoch() { return now_epoch(); }
int rtc_hour()    { return (now_epoch() % 86400) / 3600; }
int rtc_minute()  { return (now_epoch() % 3600) / 60; }
int rtc_weekday() { return (int)((now_epoch() / 86400 + 4) % 7); }   // 1970-01-01 was a Thursday
int rtc_day() {
    int y, m, d;
    civil_from_days(now_epoch() / 86400, y, m, d);
    return d;
}
