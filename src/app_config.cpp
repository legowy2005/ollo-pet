#include "app_config.h"
#include <LittleFS.h>
#include <ArduinoJson.h>

AppConfig g_cfg;

static const char *DEFAULT_JSON =
    "{\"menu\":[\"games\",\"hacking\",\"todo\",\"settings\",\"recorder\"],"
    "\"folders\":{\"games\":[\"clicker\",\"rocket\",\"pong\"],"
    "\"hacking\":[\"spoofer\",\"wall_sensor\",\"laser_mic\"]}}";

static void fill(IdList &l, JsonArrayConst a) {
    l.n = 0;
    for (JsonVariantConst v : a) {
        if (l.n >= CFG_MAX_ITEMS) break;
        const char *s = v.as<const char *>();
        if (!s) continue;
        strlcpy(l.id[l.n], s, sizeof(l.id[0]));
        l.n++;
    }
}

static bool parse(const char *json, AppConfig &out) {
    JsonDocument doc;
    if (deserializeJson(doc, json)) return false;
    AppConfig c;
    fill(c.menu, doc["menu"].as<JsonArrayConst>());
    fill(c.games, doc["folders"]["games"].as<JsonArrayConst>());
    fill(c.hacking, doc["folders"]["hacking"].as<JsonArrayConst>());
    if (c.menu.n == 0) return false;
    out = c;
    return true;
}

void config_load() {
    LittleFS.begin(true);   // true = format on first use
    File f = LittleFS.open("/config.json", "r");
    if (f) {
        String s = f.readString();
        f.close();
        if (parse(s.c_str(), g_cfg)) return;
    }
    parse(DEFAULT_JSON, g_cfg);
}

bool config_apply_json(const char *json) {
    AppConfig c;
    if (!parse(json, c)) return false;
    g_cfg = c;
    File f = LittleFS.open("/config.json", "w");
    if (f) {
        f.print(json);
        f.close();
    }
    return true;
}
