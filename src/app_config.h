#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

#define CFG_MAX_ITEMS 12
#define CFG_MAX_NAMES 24    // renamed apps
#define CFG_MAX_CUSTOM 6    // apps installed from the editor
#define CFG_MAX_LINES 10    // lines of text in one installed app

struct IdList {
    int n;
    char id[CFG_MAX_ITEMS][16];
};

struct NameOv {              // a rename: app id -> new name
    char id[16];
    char name[24];
};

struct CustomApp {           // an app installed from the editor (a list of lines for now)
    char id[16];
    char name[24];
    int n;
    char line[CFG_MAX_LINES][32];
};

// What the editor app edits.
struct AppConfig {
    IdList menu;
    IdList games;
    IdList hacking;
    int n_names;
    NameOv names[CFG_MAX_NAMES];
    int n_custom;
    CustomApp custom[CFG_MAX_CUSTOM];
    uint8_t theme;           // 0 = dark, 1 = light
};

extern AppConfig g_cfg;

// Load /config.json from flash (or defaults if missing/broken).
void config_load();

// Parse + validate + save a new config. Returns false (and changes nothing) if invalid.
bool config_apply_json(const char *json);

// Write the current g_cfg to flash (used after changing the theme on the device).
bool config_save();

// Fill a JSON document with the current config (same shape the editor sends).
void config_to_doc(JsonDocument &doc);

// Rename override or installed-app name for an id; nullptr if there is none.
const char *config_name(const char *id);
const CustomApp *config_custom(const char *id);
