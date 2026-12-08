#include "ble_sync.h"
#include "app_config.h"
#include "menu_ui.h"
#include "rtc_soft.h"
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

// BLE callbacks run on the NimBLE task. They only fill this buffer; ble_sync_poll() does the real work.
static std::mutex mtx;
static String rx_buf;      // line being assembled
static String pending;     // finished line waiting for loop()
static bool have_line = false;

class ServerCb : public NimBLEServerCallbacks {
    void onConnect(NimBLEServer *, NimBLEConnInfo &) override {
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
    if (on == ble_on) return;
    save_pref(on);
    if (on) ble_start();
    else ble_stop();
}

void ble_sync_poll() {
    if (!ble_on) return;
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
    } else if (line.startsWith("TIME ")) {
        rtc_set_epoch(strtoul(line.c_str() + 5, nullptr, 10));   // local time, seconds since 1970
        send_line("{\"ok\":true}");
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
