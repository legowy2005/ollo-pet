#include "storage.h"
#include "pins.h"
#include "rtc_soft.h"
#include <string.h>
#include <stdio.h>

#include "esp_idf_version.h"
#include "esp_flash.h"
#include "esp_flash_spi_init.h"
#include "esp_partition.h"
#include "driver/spi_common.h"

fs::LittleFSFS dataFS;
fs::LittleFSFS recFS;

static esp_flash_t *ext_flash = nullptr;
static bool ext_ok = false;

// The display (LovyanGFX) owns SPI2_HOST, so the flash chip gets SPI3_HOST.
#define EXT_SPI_HOST   SPI3_HOST
#define EXT_FLASH_MHZ  20          // raise to 40 once it works reliably on your wiring

// ------------------------------------------------------------
//  Attach the W25Q128 and expose it as two partitions
// ------------------------------------------------------------
static bool attach_chip() {
    spi_bus_config_t bus = {};
    bus.mosi_io_num = PIN_FLASH_MOSI;
    bus.miso_io_num = PIN_FLASH_MISO;
    bus.sclk_io_num = PIN_FLASH_SCK;
    bus.quadwp_io_num = -1;          // WP and HOLD are tied to 3.3V, plain 1-bit SPI
    bus.quadhd_io_num = -1;
    bus.max_transfer_sz = 4096;
    esp_err_t e = spi_bus_initialize(EXT_SPI_HOST, &bus, SPI_DMA_CH_AUTO);
    if (e != ESP_OK) { Serial.printf("[storage] spi_bus_initialize failed: 0x%x\n", e); return false; }

    esp_flash_spi_device_config_t dev = {};
    dev.host_id = EXT_SPI_HOST;
    dev.cs_io_num = PIN_FLASH_CS;
    dev.io_mode = SPI_FLASH_FASTRD;  // fast read, but data on one line only (no DIO/QIO)
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 0, 0)
    dev.freq_mhz = EXT_FLASH_MHZ;
#else
    dev.speed = ESP_FLASH_20MHZ;
#endif
    e = spi_bus_add_flash_device(&ext_flash, &dev);
    if (e != ESP_OK) { Serial.printf("[storage] add_flash_device failed: 0x%x\n", e); return false; }

    e = esp_flash_init(ext_flash);
    if (e != ESP_OK) { Serial.printf("[storage] flash init failed: 0x%x (check wiring)\n", e); return false; }

    uint32_t id = 0;
    esp_flash_read_id(ext_flash, &id);
    if (id != FLASH_JEDEC_ID && id != 0xEF7018) {   // 0xEF7018 = W25Q128 "-M" version
        Serial.printf("[storage] unexpected flash ID 0x%06X (expected 0x%06X)\n",
                      (unsigned)id, (unsigned)FLASH_JEDEC_ID);
        return false;
    }
    return true;
}

static bool register_and_mount(fs::LittleFSFS &vol, const char *label, const char *base,
                               size_t offset, size_t size) {
    const esp_partition_t *p = nullptr;
    esp_err_t e = esp_partition_register_external(ext_flash, offset, size, label,
                                                  ESP_PARTITION_TYPE_DATA,
                                                  ESP_PARTITION_SUBTYPE_DATA_SPIFFS, &p);
    if (e != ESP_OK) { Serial.printf("[storage] register %s failed: 0x%x\n", label, e); return false; }
    // formatOnFail = true is safe here: the chip ID was already verified, so a mount
    // failure means a blank (first boot) or corrupted volume, not a missing chip.
    if (!vol.begin(true, base, 5, label)) {
        Serial.printf("[storage] mount %s failed\n", label);
        return false;
    }
    return true;
}

bool storage_init() {
    // Internal system volume. config_load() calls the same begin() later, which is harmless.
    if (!LittleFS.begin(true)) Serial.println("[storage] internal LittleFS mount failed");

    ext_ok = false;
    if (attach_chip()) {
        const size_t data_bytes = FLASH_SIZE_BYTES - EXT_REC_BYTES;
        bool a = register_and_mount(dataFS, "datafs", "/extdata", 0, data_bytes);
        bool b = register_and_mount(recFS,  "recfs",  "/extrec",  data_bytes, EXT_REC_BYTES);
        ext_ok = a && b;
    }

    if (ext_ok) {
        dataFS.mkdir("/apps");
        dataFS.mkdir("/save");
        dataFS.mkdir("/misc");
        storage_rec_repair();
    }
    storage_print_report();
    return ext_ok;
}

bool storage_ext_ready() { return ext_ok; }

void storage_print_report() {
    Serial.printf("[storage] sysFS  : %u / %u bytes used\n",
                  (unsigned)LittleFS.usedBytes(), (unsigned)LittleFS.totalBytes());
    if (!ext_ok) { Serial.println("[storage] external flash NOT available"); return; }
    Serial.printf("[storage] dataFS : %u / %u bytes used\n",
                  (unsigned)dataFS.usedBytes(), (unsigned)dataFS.totalBytes());
    Serial.printf("[storage] recFS  : %u / %u bytes used (~%u s free)\n",
                  (unsigned)recFS.usedBytes(), (unsigned)recFS.totalBytes(),
                  (unsigned)storage_rec_free_seconds());
}

// ------------------------------------------------------------
//  Atomic write + game saves
// ------------------------------------------------------------
bool storage_write_atomic(fs::FS &fs, const char *path, const void *buf, size_t len) {
    String tmp = String(path) + ".tmp";
    File f = fs.open(tmp, "w");
    if (!f) return false;
    size_t w = f.write((const uint8_t *)buf, len);
    f.close();
    if (w != len) { fs.remove(tmp); return false; }
    if (fs.rename(tmp, path)) return true;      // littlefs replaces the target atomically
    fs.remove(path);                            // fallback if rename refused to overwrite
    if (fs.rename(tmp, path)) return true;
    fs.remove(tmp);
    return false;
}

bool storage_save_game(const char *game, const void *buf, size_t len) {
    if (!ext_ok) return false;
    String p = String("/save/") + game + ".bin";
    return storage_write_atomic(dataFS, p.c_str(), buf, len);
}

size_t storage_load_game(const char *game, void *buf, size_t max_len) {
    if (!ext_ok) return 0;
    String p = String("/save/") + game + ".bin";
    File f = dataFS.open(p, "r");
    if (!f) return 0;
    size_t n = f.read((uint8_t *)buf, max_len);
    f.close();
    return n;
}

// ------------------------------------------------------------
//  Recordings (16-bit mono PCM WAV)
// ------------------------------------------------------------
struct __attribute__((packed)) WavHeader {
    char     riff[4]; uint32_t size; char wave[4];
    char     fmt[4];  uint32_t fmt_size;
    uint16_t format, channels;
    uint32_t rate, byte_rate;
    uint16_t block_align, bits;
    char     data[4]; uint32_t data_size;
};

static void wav_fill(WavHeader &h, uint32_t data_bytes) {
    memcpy(h.riff, "RIFF", 4); memcpy(h.wave, "WAVE", 4);
    memcpy(h.fmt, "fmt ", 4);  memcpy(h.data, "data", 4);
    h.size = 36 + data_bytes;
    h.fmt_size = 16; h.format = 1; h.channels = 1;
    h.rate = REC_SAMPLE_RATE; h.byte_rate = REC_SAMPLE_RATE * 2;
    h.block_align = 2; h.bits = 16;
    h.data_size = data_bytes;
}

static const char *base_name(const char *n) {
    const char *s = strrchr(n, '/');
    return s ? s + 1 : n;
}

static uint32_t next_rec_index() {
    uint32_t best = 0;
    File root = recFS.open("/");
    if (!root) return 1;
    for (File f = root.openNextFile(); f; f = root.openNextFile()) {
        unsigned idx;
        if (sscanf(base_name(f.name()), "rec_%u.wav", &idx) == 1 && idx > best) best = idx;
    }
    return best + 1;
}

uint32_t storage_rec_free_seconds() {
    if (!ext_ok) return 0;
    size_t total = recFS.totalBytes(), used = recFS.usedBytes();
    if (total <= used + REC_MIN_FREE_BYTES) return 0;
    return (uint32_t)((total - used - REC_MIN_FREE_BYTES) / (REC_SAMPLE_RATE * 2));
}

void storage_rec_repair() {
    // A power cut mid-recording leaves a header that says "0 bytes". Patch those files.
    File root = recFS.open("/");
    if (!root) return;
    String todo[8];
    int n = 0;
    for (File f = root.openNextFile(); f && n < 8; f = root.openNextFile()) {
        const char *nm = base_name(f.name());
        if (strncmp(nm, "rec_", 4) == 0 && f.size() > sizeof(WavHeader)) {
            WavHeader h;
            if (f.read((uint8_t *)&h, sizeof h) == sizeof h && h.data_size == 0)
                todo[n++] = String("/") + nm;
        }
    }
    for (int i = 0; i < n; i++) {
        File f = recFS.open(todo[i], "r+");
        if (!f) continue;
        uint32_t data = f.size() - sizeof(WavHeader);
        WavHeader h; wav_fill(h, data);
        f.seek(0);
        f.write((uint8_t *)&h, sizeof h);
        f.close();
        Serial.printf("[storage] repaired %s (%u bytes of audio)\n", todo[i].c_str(), (unsigned)data);
    }
}

bool RecWriter::begin() {
    if (!ext_ok) return false;
    if (recFS.totalBytes() < recFS.usedBytes() + REC_MIN_FREE_BYTES) return false;
    snprintf(_path, sizeof(_path), "/rec_%04u_%lu.wav", (unsigned)next_rec_index(), rtc_epoch());   // time is kept in the name
    _f = recFS.open(_path, "w");
    if (!_f) return false;
    WavHeader h; wav_fill(h, 0);
    _f.write((uint8_t *)&h, sizeof h);
    _bytes = 0;
    return true;
}

size_t RecWriter::write(const uint8_t *d, size_t n) {
    if (!_f) return 0;
    size_t w = _f.write(d, n);
    _bytes += w;
    return w;
}

bool RecWriter::end() {
    if (!_f) return false;
    WavHeader h; wav_fill(h, _bytes);
    _f.seek(0);
    _f.write((uint8_t *)&h, sizeof h);
    _f.close();
    return true;
}

void RecWriter::abort() {
    if (_f) _f.close();
    if (_path[0]) recFS.remove(_path);
    _bytes = 0;
}
