#include "app_config.h"
#include <LittleFS.h>

AppConfig g_cfg;
static AppConfig tmp;   // scratch copy, static because AppConfig is too big for the task stack

static const char *DEFAULT_JSON =
    "{\"menu\":[\"games\",\"hacking\",\"todo\",\"settings\",\"recorder\"],"
    "\"folders\":{\"games\":[\"clicker\",\"rocket\",\"pong\"],"
    "\"hacking\":[\"spoofer\",\"wall_sensor\",\"laser_mic\"]}}";

static void fill(IdList &l, JsonArrayConst a) {
    l.n = 0;
    for (JsonVariantConst v : a) {
        if (l.n >= CFG_MAX_ITEMS) break;
        const char *s = v.as<const char *>();
        if (!s || !*s) continue;
        strlcpy(l.id[l.n], s, sizeof(l.id[0]));
        l.n++;
    }
}

static bool parse(const char *json, AppConfig &out) {
    JsonDocument doc;
    if (deserializeJson(doc, json)) return false;
    memset(&tmp, 0, sizeof(tmp));

    fill(tmp.menu, doc["menu"].as<JsonArrayConst>());
    fill(tmp.games, doc["folders"]["games"].as<JsonArrayConst>());
    fill(tmp.hacking, doc["folders"]["hacking"].as<JsonArrayConst>());
    if (tmp.menu.n == 0) return false;

    for (JsonPairConst kv : doc["names"].as<JsonObjectConst>()) {
        if (tmp.n_names >= CFG_MAX_NAMES) break;
        const char *v = kv.value().as<const char *>();
        if (!v || !*v) continue;
        strlcpy(tmp.names[tmp.n_names].id, kv.key().c_str(), sizeof(tmp.names[0].id));
        strlcpy(tmp.names[tmp.n_names].name, v, sizeof(tmp.names[0].name));
        tmp.n_names++;
    }

    for (JsonObjectConst a : doc["custom"].as<JsonArrayConst>()) {
        if (tmp.n_custom >= CFG_MAX_CUSTOM) break;
        const char *id = a["id"].as<const char *>();
        const char *nm = a["name"].as<const char *>();
        if (!id || !*id || !nm || !*nm) continue;
        CustomApp &c = tmp.custom[tmp.n_custom++];
        strlcpy(c.id, id, sizeof(c.id));
        strlcpy(c.name, nm, sizeof(c.name));
        for (JsonVariantConst v : a["items"].as<JsonArrayConst>()) {
            if (c.n >= CFG_MAX_LINES) break;
            const char *s = v.as<const char *>();
            if (s) strlcpy(c.line[c.n++], s, sizeof(c.line[0]));
        }
    }

    const char *th = doc["theme"] | "dark";
    tmp.theme = strcmp(th, "light") == 0 ? 1 : 0;

    out = tmp;
    return true;
}

void config_to_doc(JsonDocument &doc) {
    JsonArray menu = doc["menu"].to<JsonArray>();
    for (int i = 0; i < g_cfg.menu.n; i++) menu.add(g_cfg.menu.id[i]);
    JsonObject f = doc["folders"].to<JsonObject>();
    JsonArray games = f["games"].to<JsonArray>();
    for (int i = 0; i < g_cfg.games.n; i++) games.add(g_cfg.games.id[i]);
    JsonArray hacking = f["hacking"].to<JsonArray>();
    for (int i = 0; i < g_cfg.hacking.n; i++) hacking.add(g_cfg.hacking.id[i]);

    JsonObject names = doc["names"].to<JsonObject>();
    for (int i = 0; i < g_cfg.n_names; i++) names[g_cfg.names[i].id] = g_cfg.names[i].name;

    JsonArray custom = doc["custom"].to<JsonArray>();
    for (int i = 0; i < g_cfg.n_custom; i++) {
        const CustomApp &c = g_cfg.custom[i];
        JsonObject o = custom.add<JsonObject>();
        o["id"] = c.id;
        o["name"] = c.name;
        JsonArray items = o["items"].to<JsonArray>();
        for (int j = 0; j < c.n; j++) items.add(c.line[j]);
    }
    doc["theme"] = g_cfg.theme ? "light" : "dark";
}

bool config_save() {
    JsonDocument doc;
    config_to_doc(doc);
    File f = LittleFS.open("/config.json", "w");
    if (!f) return false;
    serializeJson(doc, f);
    f.close();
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
    if (!parse(json, g_cfg)) return false;   // on failure g_cfg is untouched
    config_save();
    return true;
}

const char *config_name(const char *id) {
    for (int i = 0; i < g_cfg.n_names; i++)
        if (strcmp(g_cfg.names[i].id, id) == 0) return g_cfg.names[i].name;
    const CustomApp *c = config_custom(id);
    return c ? c->name : nullptr;
}

const CustomApp *config_custom(const char *id) {
    for (int i = 0; i < g_cfg.n_custom; i++)
        if (strcmp(g_cfg.custom[i].id, id) == 0) return &g_cfg.custom[i];
    return nullptr;
}
