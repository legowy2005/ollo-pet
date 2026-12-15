#include "app_config.h"
#include "storage.h"

AppConfig g_cfg;
static AppConfig tmp;   // scratch copy, static because AppConfig is too big for the task stack

static const char *DEFAULT_JSON =
    "{\"menu\":[\"games\",\"hacking\",\"todo\",\"settings\",\"recorder\",\"sync\"],"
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

// one installed app <-> one JSON object
static void add_custom(AppConfig &cfg, JsonObjectConst a) {
    if (cfg.n_custom >= CFG_MAX_CUSTOM) return;
    const char *id = a["id"].as<const char *>();
    const char *nm = a["name"].as<const char *>();
    if (!id || !*id || !nm || !*nm) return;
    CustomApp &c = cfg.custom[cfg.n_custom++];
    memset(&c, 0, sizeof(c));
    strlcpy(c.id, id, sizeof(c.id));
    strlcpy(c.name, nm, sizeof(c.name));
    for (JsonVariantConst v : a["items"].as<JsonArrayConst>()) {
        if (c.n >= CFG_MAX_LINES) break;
        const char *s = v.as<const char *>();
        if (s) strlcpy(c.line[c.n++], s, sizeof(c.line[0]));
    }
}

static void custom_to_json(const CustomApp &c, JsonObject o) {
    o["id"] = c.id;
    o["name"] = c.name;
    JsonArray items = o["items"].to<JsonArray>();
    for (int j = 0; j < c.n; j++) items.add(c.line[j]);
}

static String app_file(const char *id) {
    String s = id;
    s.replace("/", "_");
    return s + ".json";
}

// Installed apps live on the external flash: /apps/<id>.json
static bool save_apps() {
    bool ok = true;
    for (int i = 0; i < g_cfg.n_custom; i++) {
        JsonDocument doc;
        custom_to_json(g_cfg.custom[i], doc.to<JsonObject>());
        String out;
        serializeJson(doc, out);
        String path = "/apps/" + app_file(g_cfg.custom[i].id);
        if (!storage_write_atomic(dataFS, path.c_str(), out.c_str(), out.length())) ok = false;
    }
    // delete apps that were uninstalled (rescan after each delete)
    bool removed = true;
    while (removed) {
        removed = false;
        File dir = dataFS.open("/apps");
        if (!dir) break;
        for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
            String name = f.name();
            name = name.substring(name.lastIndexOf('/') + 1);
            bool keep = false;
            for (int i = 0; i < g_cfg.n_custom; i++)
                if (name == app_file(g_cfg.custom[i].id)) keep = true;
            if (!keep) {
                f.close();
                removed = dataFS.remove("/apps/" + name);
                break;
            }
        }
    }
    return ok;
}

static void load_apps() {
    File dir = dataFS.open("/apps");
    if (!dir) return;
    for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
        if (!String(f.name()).endsWith(".json")) continue;
        JsonDocument doc;
        if (!deserializeJson(doc, f)) add_custom(g_cfg, doc.as<JsonObjectConst>());
    }
}

// layouts saved before Sync existed get it added to the main menu
static void ensure_sync() {
    for (int i = 0; i < g_cfg.menu.n; i++)
        if (!strcmp(g_cfg.menu.id[i], "sync")) return;
    if (g_cfg.menu.n < CFG_MAX_ITEMS) strlcpy(g_cfg.menu.id[g_cfg.menu.n++], "sync", sizeof(g_cfg.menu.id[0]));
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

    for (JsonObjectConst a : doc["custom"].as<JsonArrayConst>()) add_custom(tmp, a);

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
    for (int i = 0; i < g_cfg.n_custom; i++) custom_to_json(g_cfg.custom[i], custom.add<JsonObject>());
    doc["theme"] = g_cfg.theme ? "light" : "dark";
}

bool config_save() {
    JsonDocument doc;
    config_to_doc(doc);
    // apps go to the external flash; if that is not available they stay in config.json
    if (storage_ext_ready() && save_apps()) doc.remove("custom");
    String out;
    serializeJson(doc, out);
    return storage_write_atomic(sysFS(), "/config.json", out.c_str(), out.length());
}

void config_load() {
    bool loaded = false;
    File f = sysFS().open("/config.json", "r");
    if (f) {
        String s = f.readString();
        f.close();
        loaded = parse(s.c_str(), g_cfg);
    }
    if (!loaded) parse(DEFAULT_JSON, g_cfg);
    ensure_sync();

    if (!storage_ext_ready()) return;
    if (g_cfg.n_custom > 0) config_save();   // move apps saved by older firmware
    else load_apps();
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
