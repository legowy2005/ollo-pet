#pragma once

// Software clock (counts from millis). Resets on power-off until we add a real RTC.
void rtc_set(int hour, int minute);   // seconds restart at 0
int rtc_hour();
int rtc_minute();
