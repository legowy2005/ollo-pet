#pragma once

// Bluetooth LE link to the OllO editor app (Nordic-UART style service).
//
// Protocol: newline-terminated JSON lines, in both directions.
//   app -> device   GET\n                       reply: full state
//                   TIME <seconds>\n    set the clock (local time, seconds since 1970), reply {"ok":true}
//                   {"menu":[..],"folders":{..}}\n   apply + save, reply: full state
//                   LS\n                        reply: {"ok":true,"files":[{v,p,s}..]}
//                   PULL <rec|data> <path>\n    reply: {"ok":true,"size":N}\n then N raw bytes
//                   SYNC <file> <files> [<bytesDone> <bytesTotal>] | END <n> | FAIL\n   shown on the Sync screen (the bytes feed its progress bar)
//   device -> app   {"ev":"sync"}\n             Sync was chosen on the device
//                   {"ok":true,"menu":[..],"folders":{..},"apps":[{id,name,folder}..]}\n
//                   {"ok":false,"err":"..."}\n
void ble_sync_init();   // starts Bluetooth only if it was left switched on
void ble_sync_poll();   // call from loop(): LVGL is not thread-safe, so BLE only queues lines

// Bluetooth on/off (Settings > Bluetooth). The choice is remembered across restarts.
// Off = the radio is fully shut down (cooler, less power).
bool ble_sync_enabled();
void ble_sync_set_enabled(bool on);

// Ask the app to sync files. Switches Bluetooth on if it is off (only until the sync is over).
// Returns the text to show on screen.
const char *ble_sync_request_files();

// The Sync screen was closed: if Bluetooth was only on for the sync, switch it off.
void ble_sync_leave();
