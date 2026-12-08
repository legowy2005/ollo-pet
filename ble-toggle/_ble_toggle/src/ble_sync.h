#pragma once

// Bluetooth LE link to the OllO editor app (Nordic-UART style service).
//
// Protocol: newline-terminated JSON lines, in both directions.
//   app -> device   GET\n                       reply: full state
//                   TIME <seconds>\n    set the clock (local time, seconds since 1970), reply {"ok":true}
//                   {"menu":[..],"folders":{..}}\n   apply + save, reply: full state
//   device -> app   {"ok":true,"menu":[..],"folders":{..},"apps":[{id,name,folder}..]}\n
//                   {"ok":false,"err":"..."}\n
void ble_sync_init();   // starts Bluetooth only if it was left switched on
void ble_sync_poll();   // call from loop(): LVGL is not thread-safe, so BLE only queues lines

// Bluetooth on/off (Settings > Bluetooth). The choice is remembered across restarts.
// Off = the radio is fully shut down (cooler, less power).
bool ble_sync_enabled();
void ble_sync_set_enabled(bool on);
