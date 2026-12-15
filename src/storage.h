#pragma once
// ============================================================
//  Ollo pet - storage layout
//
//  INTERNAL flash (ESP32-S3, 4 MB)       -> OS + system data
//    factory app   firmware: OS, the 5 main folders, recorder app
//    spiffs        LittleFS "sysFS": /config.json, system data
//    nvs           Preferences (BLE on/off etc.)
//
//  EXTERNAL flash (W25Q128, 16 MB)       -> user data, two LittleFS volumes
//    dataFS (first 6 MB)   /apps/   downloaded apps
//                          /save/   game progress
//                          /misc/   everything else
//    recFS  (last 10 MB)   /rec_0001.wav, /rec_0002.wav ...
//
//  Two volumes on purpose: a full recorder can never starve game saves
//  or app installs, so no software quota code is needed.
// ============================================================
#include <Arduino.h>
#include <FS.h>
#include <LittleFS.h>

#define EXT_REC_BYTES    (10UL * 1024UL * 1024UL)   // recordings volume
// the data volume gets the rest of the chip: FLASH_SIZE_BYTES - EXT_REC_BYTES

#define REC_SAMPLE_RATE  16000                      // Hz, mono, 16-bit PCM = 32 KB/s
#define REC_MIN_FREE_BYTES (64UL * 1024UL)          // refuse to start with less free

extern fs::LittleFSFS dataFS;   // external: /apps /save /misc
extern fs::LittleFSFS recFS;    // external: recordings

// Internal system volume = the normal Arduino `LittleFS` object.
inline fs::FS &sysFS() { return LittleFS; }

// Call once in setup(), BEFORE config_load().
// Returns true if the external flash chip + both volumes are usable.
// The internal volume is mounted either way.
bool storage_init();
bool storage_ext_ready();

// Write a file so power loss can never leave it half-written:
// data goes to "<path>.tmp" first, then it is renamed over the real file.
bool storage_write_atomic(fs::FS &fs, const char *path, const void *buf, size_t len);

// Game progress: /save/<game>.bin on the external flash (atomic).
bool storage_save_game(const char *game, const void *buf, size_t len);
// Returns bytes read, 0 if there is no save yet.
size_t storage_load_game(const char *game, void *buf, size_t max_len);

// Recordings -------------------------------------------------
uint32_t storage_rec_free_seconds();   // how much more audio fits
void     storage_rec_repair();         // fix headers of files cut off by power loss

class RecWriter {
public:
    bool     begin();                          // opens the next /rec_NNNN.wav
    size_t   write(const uint8_t *d, size_t n);
    void     flush() { if (_f) _f.flush(); }
    bool     end();                            // finalises the WAV header and closes
    void     abort();                          // closes and deletes the file
    uint32_t seconds() const { return _bytes / (REC_SAMPLE_RATE * 2); }
    const char *path() const { return _path; }
private:
    File     _f;
    char     _path[40] = {0};
    uint32_t _bytes = 0;
};

// Prints sizes and free space of all three volumes to Serial.
void storage_print_report();
