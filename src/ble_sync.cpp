#include "ble_sync.h"
#include "app_config.h"
#include "menu_ui.h"
#include "rtc_soft.h"
#include "storage.h"
#include <Arduino.h>
#include <ArduinoJson.h>
#include <NimBLEDevice.h>
#include <Preferences.h>
#include <mutex>

// Same UUIDs as the Nordic UART service, so nRF Connect / any BLE terminal app can test it too.
#define SVC_UUID "6e400001-b5a3-f393-e0a9-e50e24dcca9e"
#define RX_UUID  "6e400002-b5a3-f393-e0a9-e50e24dcca9e"   // app writes here
#define TX_UUID  "6e400003-b5a3-f393-e0a9-e50e24dcca9e"   // device notifies here

static NimBLECharacteristic *tx = nullptr;
static volatile bool connected = false;
static volatile uint16_t chunk = 20;     // notify payload size = MTU - 3
static bool ble_on = false;              // is the radio running right now?
static bool ble_temp = false;            // switched on only for a Sync (not saved), goes off again afterwards
static bool sync_wanted = false;         // Sync was chosen before the app was connected
static uint32_t off_at = 0;              // millis() when the temporary Bluetooth goes off, 0 = not planned

static void ble_start();
static void ble_stop();

// BLE callbacks run on the NimBLE task. They only fill this buffer; ble_sync_poll() does the real work.
static std::mutex mtx;
static String rx_buf;      // line being assembled
static String pending;     // finished line waiting for loop()
static bool have_line = false;

class ServerCb : public NimBLEServerCallbacks {
    void onConnect(NimBLEServer *server, NimBLEConnInfo &info) override {
        server->updateConnParams(info.getConnHandle(), 12, 24, 0, 200);   // faster file transfer
        connected = true;
        chunk = 20;
    }
    void onDisconnect(NimBLEServer *, NimBLEConnInfo &, int) override {
        connected = false;
        NimBLEDevice::startAdvertising();   // so the app can reconnect
    }
    void onMTUChange(uint16_t mtu, NimBLEConnInfo &) override {
        chunk = constrain((int)mtu - 3, 20, 180);
    }
};

class RxCb : public NimBLECharacteristicCallbacks {
    void onWrite(NimBLECharacteristic *c, NimBLEConnInfo &) override {
        NimBLEAttValue v = c->getValue();
        std::lock_guard<std::mutex> lock(mtx);
        for (size_t i = 0; i < v.length(); i++) {
            char ch = (char)v.data()[i];
            if (ch == '\r') continue;
            if (ch == '\n') {
                if (!have_line && rx_buf.length() > 0) {
                    pending = rx_buf;
                    have_line = true;
                }
                rx_buf = "";
            } else if (rx_buf.length() < 6000) {
                rx_buf += ch;
            } else {
                rx_buf = "";   // runaway line, drop it
            }
        }
    }
};

static void send_line(const String &s) {
    if (!connected || !tx) return;
    String m = s + "\n";
    size_t off = 0;
    while (off < m.length() && connected) {
        size_t n = min((size_t)chunk, m.length() - off);
        tx->notify((const uint8_t *)m.c_str() + off, n);
        off += n;
        delay(10);   // give the BLE stack time to drain
    }
}

static void send_state() {
    JsonDocument doc;
    doc["ok"] = true;
    config_to_doc(doc);   // menu, folders, names, custom apps, theme
    JsonArray apps = doc["apps"].to<JsonArray>();   // built-in apps the firmware knows
    for (int i = 0; i < menu_ui_app_count(); i++) {
        JsonObject a = apps.add<JsonObject>();
        a["id"] = menu_ui_app_id(i);
        a["name"] = menu_ui_app_name(i);
        a["folder"] = menu_ui_app_is_folder(i);
    }
    String out;
    serializeJson(doc, out);
    send_line(out);
}

// ---------- file sync (device -> app) ----------
static File xf;                  // file being sent
static uint32_t x_left = 0;
static uint8_t x_buf[180];
static size_t x_len = 0;         // bytes read but not accepted by the radio yet
static uint32_t x_size = 0;      // size of the file being sent
static uint32_t sync_base = 0;   // bytes of all files finished before this one (told by the app)
static uint32_t sync_total = 0;  // bytes of the whole sync, 0 = the app did not say

// bar on the Sync screen, from what has really left the radio
static void update_bar() {
    if (sync_total) menu_ui_sync_bar((int)(((uint64_t)sync_base + (x_size - x_left)) * 100 / sync_total));
}

static void xfer_stop() {
    if (xf) xf.close();
    x_left = 0;
    x_len = 0;
}

// sends a few chunks per loop() so the screen and buttons stay alive
static void xfer_pump() {
    for (int i = 0; i < 8 && x_left; i++) {
        if (!x_len) x_len = xf.read(x_buf, min((uint32_t)chunk, x_left));
        if (!x_len) { xfer_stop(); return; }          // read error, the app times out
        if (!tx->notify(x_buf, x_len)) return;        // radio busy, retry next time
        x_left -= x_len;
        x_len = 0;
    }
    static uint32_t last = 0;
    if (millis() - last > 200 || !x_left) {   // redrawing on every chunk would slow the transfer
        last = millis();
        update_bar();
    }
    if (!x_left) xfer_stop();
}

static void list_dir(JsonArray out, fs::FS &fs, const char *vol, const char *dir) {
    File root = fs.open(dir);
    if (!root) return;
    for (File f = root.openNextFile(); f; f = root.openNextFile()) {
        if (f.isDirectory()) continue;
        String name = f.name();
        name = name.substring(name.lastIndexOf('/') + 1);
        if (name.endsWith(".tmp")) continue;
        String path = String(dir);
        if (!path.endsWith("/")) path += "/";
        path += name;
        JsonObject o = out.add<JsonObject>();
        o["v"] = vol;
        o["p"] = path;
        o["s"] = f.size();
    }
}

static void send_file_list() {
    if (!storage_ext_ready()) { send_line("{\"ok\":false,\"err\":\"no external flash\"}"); return; }
    JsonDocument doc;
    doc["ok"] = true;
    JsonArray files = doc["files"].to<JsonArray>();
    list_dir(files, recFS, "rec", "/");
    list_dir(files, dataFS, "data", "/apps");
    list_dir(files, dataFS, "data", "/save");
    list_dir(files, dataFS, "data", "/misc");
    String out;
    serializeJson(doc, out);
    send_line(out);
}

// "rec /rec_0001_123.wav" or "data /save/pong.bin"
static void start_file(const String &arg) {
    xfer_stop();
    int sp = arg.indexOf(' ');
    String vol = arg.substring(0, sp), path = arg.substring(sp + 1);
    if (sp > 0 && storage_ext_ready() && path.startsWith("/") && path.indexOf("..") < 0)
        xf = (vol == "rec" ? recFS : dataFS).open(path, "r");
    if (!xf) { send_line("{\"ok\":false,\"err\":\"file not found\"}"); return; }
    x_left = x_size = xf.size();
    send_line(String("{\"ok\":true,\"size\":") + x_left + "}");   // raw bytes follow
    if (!x_left) xfer_stop();
}

// "2 5 1000 9000" = file 2 of 5, 1000 of 9000 bytes already done (the bytes are optional),
// "END 5" = finished, "FAIL"
static void show_progress(const String &arg) {
    String s;
    if (arg.startsWith("END ") || arg == "FAIL") {
        sync_wanted = false;
        if (ble_temp) off_at = millis() + 1500;   // after the reply below has been sent
    }
    if (arg.startsWith("END ")) {
        s = arg.substring(4) == "0" ? String("Already up to date") : "Done! " + arg.substring(4) + " files synced";
        if (arg.substring(4) != "0") menu_ui_sync_bar(100);
    } else if (arg == "FAIL") s = "Sync failed";
    else {
        unsigned done = 0, total = 0, base = 0, all = 0;
        sscanf(arg.c_str(), "%u %u %u %u", &done, &total, &base, &all);
        sync_base = base;
        sync_total = all;
        s = "Syncing " + String(done) + " / " + String(total);
        if (all) menu_ui_sync_bar((int)((uint64_t)base * 100 / all));
    }
    menu_ui_sync_status(s.c_str());
    send_line("{\"ok\":true}");
}

const char *ble_sync_request_files() {
    sync_base = sync_total = 0;
    menu_ui_sync_bar(0);
    if (!ble_on) {
        ble_start();      // not saved: the Bluetooth choice in Settings stays as it was
        ble_temp = true;
    }
    off_at = 0;
    sync_wanted = !connected;
    if (!connected) return "Waiting for the app to connect...";   // it is told as soon as it asks for the state
    send_line("{\"ev\":\"sync\"}");
    return "Waiting for the app...";
}

void ble_sync_leave() {
    sync_wanted = false;
    off_at = 0;
    if (ble_temp && ble_on) ble_stop();
    ble_temp = false;
}

static bool load_pref() {
    Preferences p;
    p.begin("ollo", false);
    bool v = p.getBool("ble", true);   // default: on
    p.end();
    return v;
}

static void save_pref(bool v) {
    Preferences p;
    p.begin("ollo", false);
    p.putBool("ble", v);
    p.end();
}

static void ble_start() {
    NimBLEDevice::init("OllO-Pet");
    NimBLEDevice::setPower(0);        // 0 dBm is plenty for a desk and runs cooler than the default
    NimBLEDevice::setMTU(185);

    NimBLEServer *server = NimBLEDevice::createServer();
    server->setCallbacks(new ServerCb());

    NimBLEService *svc = server->createService(SVC_UUID);
    NimBLECharacteristic *rx = svc->createCharacteristic(RX_UUID, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
    rx->setCallbacks(new RxCb());
    tx = svc->createCharacteristic(TX_UUID, NIMBLE_PROPERTY::NOTIFY);
    svc->start();

    NimBLEAdvertising *adv = NimBLEDevice::getAdvertising();
    adv->setName("OllO-Pet");
    adv->addServiceUUID(SVC_UUID);
    adv->enableScanResponse(true);
    adv->setMinInterval(320);         // advertise every 200-400 ms instead of the fast default
    adv->setMaxInterval(640);
    adv->start();
    ble_on = true;
    Serial.println("ble: advertising as OllO-Pet");
}

static void ble_stop() {
    xfer_stop();
    NimBLEDevice::deinit(true);       // shuts the radio down completely
    tx = nullptr;
    connected = false;
    {
        std::lock_guard<std::mutex> lock(mtx);
        rx_buf = "";
        pending = "";
        have_line = false;
    }
    ble_on = false;
    Serial.println("ble: off");
}

void ble_sync_init() {
    if (load_pref()) ble_start();
    else Serial.println("ble: off (switched off in Settings)");
}

bool ble_sync_enabled() {
    return ble_on;
}

void ble_sync_set_enabled(bool on) {
    ble_temp = false;   // an explicit choice in Settings wins
    if (on == ble_on) return;
    save_pref(on);
    if (on) ble_start();
    else ble_stop();
}

void ble_sync_poll() {
    if (!ble_on) return;
    if (off_at && !x_left && (int32_t)(millis() - off_at) >= 0) {   // sync finished: Bluetooth was only on for it
        off_at = 0;
        ble_temp = false;
        ble_stop();
        return;
    }
    if (x_left) {
        if (connected) { xfer_pump(); return; }
        xfer_stop();
    }
    String line;
    {
        std::lock_guard<std::mutex> lock(mtx);
        if (!have_line) return;
        line = pending;
        have_line = false;
    }
    line.trim();

    if (line == "GET") {
        send_state();
        if (sync_wanted) {   // the app is up and listening now, tell it Sync was chosen
            sync_wanted = false;
            send_line("{\"ev\":\"sync\"}");
        }
    } else if (line.startsWith("TIME ")) {
        rtc_set_epoch(strtoul(line.c_str() + 5, nullptr, 10));   // local time, seconds since 1970
        send_line("{\"ok\":true}");
    } else if (line == "LS") {
        send_file_list();
    } else if (line.startsWith("PULL ")) {
        start_file(line.substring(5));
    } else if (line.startsWith("SYNC ")) {
        show_progress(line.substring(5));
    } else if (line.startsWith("{")) {
        if (config_apply_json(line.c_str())) {
            menu_ui_reload();
            Serial.println("config saved (ble)");
            send_state();   // echo what is really stored so the app can verify it
        } else {
            send_line("{\"ok\":false,\"err\":\"invalid config\"}");
        }
    } else {
        send_line("{\"ok\":false,\"err\":\"unknown command\"}");
    }
}
