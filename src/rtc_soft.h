#pragma once

// Software clock (counts from millis). Starts at the firmware build time and resets on
// power-off; the editor app sets the real date and time every time it connects.
void rtc_set(int hour, int minute);        // keeps the date, seconds restart at 0
void rtc_set_epoch(unsigned long local);   // local time as seconds since 1970-01-01
unsigned long rtc_epoch();                 // now, local seconds since 1970
int rtc_hour();
int rtc_minute();
int rtc_weekday();   // 0 = Sunday
int rtc_day();       // day of the month, 1..31
