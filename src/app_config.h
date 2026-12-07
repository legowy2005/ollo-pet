#pragma once
#include <Arduino.h>

#define CFG_MAX_ITEMS 12

struct IdList {
    int n;
    char id[CFG_MAX_ITEMS][16];
};

// What the web/companion app edits: order of the main menu and the apps inside each folder.
struct AppConfig {
    IdList menu;
    IdList games;
    IdList hacking;
};

extern AppConfig g_cfg;

// Load /config.json from flash (or defaults if missing/broken).
void config_load();

// Parse + validate + save a new config. Returns false (and changes nothing) if invalid.
bool config_apply_json(const char *json);
