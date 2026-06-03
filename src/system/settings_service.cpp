#include "settings_service.h"
#include "../config/constants.h"
#include "../controllers/grind_mode.h"
#include <Arduino.h>
#include <algorithm>
#include <cstring>
#include <cstdio>

SettingsService settings_service;

// Canonical registry. `key` is the web/POST field name, `json_key` (when non-null)
// is what GET /api/settings emits. NVS namespace/key match the existing scattered
// usage exactly, so no data migration is required.
static const SettingDef kSettings[] = {
    // --- Connectivity ---
    { "ble_startup",   nullptr, "bluetooth", "startup",   SettingType::BOOL,  1, 0, 0 },
    { "wifi_enabled",  nullptr, "wifi",      "enabled",   SettingType::BOOL,  0, 0, 0 },
    { "wifi_startup",  nullptr, "wifi",      "autostart", SettingType::BOOL,  0, 0, 0 },

    // --- System / behaviour ---
    { "logging_enabled", nullptr, "logging",   "enabled",     SettingType::BOOL, 0, 0, 0 },
    { "swipe_enabled",   nullptr, "swipe",     "enabled",     SettingType::BOOL, 0, 0, 0 },
    { "auto_start",      nullptr, "autogrind", "auto_start",  SettingType::BOOL, 0, 0, 0 },
    { "auto_return",     nullptr, "autogrind", "auto_return", SettingType::BOOL, 0, 0, 0 },

    // --- Grinding (main "grinder" namespace) ---
    { "grind_mode", "grind_mode_index", "grinder", "grind_mode",       SettingType::INT,
      static_cast<int>(GrindMode::WEIGHT), 0, 1 },
    { "purge_mode", "purge_mode_index", "grinder", "grinder_mode",     SettingType::INT,
      GRIND_PURGE_MODE_DEFAULT, 0, 1 },
    { "purge_amount_g", nullptr, "grinder", "grinder_amt_g", SettingType::FLOAT,
      GRIND_PURGE_AMOUNT_DEFAULT_G, GRIND_PURGE_AMOUNT_MIN_G, GRIND_PURGE_AMOUNT_MAX_G },
    { "freshness_hours", nullptr, "grinder", "freshness_hrs", SettingType::FLOAT,
      GRIND_FRESHNESS_DEFAULT_HOURS, 0.5f, 48.0f },

    // --- Display ---
    { "brightness_normal", nullptr, "brightness", "normal", SettingType::FLOAT,
      USER_SCREEN_BRIGHTNESS_NORMAL, 0.15f, 1.0f },
    { "brightness_screensaver", nullptr, "brightness", "screensaver", SettingType::FLOAT,
      USER_SCREEN_BRIGHTNESS_DIMMED, 0.15f, 1.0f },
};

static constexpr size_t kSettingsCount = sizeof(kSettings) / sizeof(kSettings[0]);

const SettingDef* SettingsService::registry() { return kSettings; }
size_t SettingsService::registry_count() { return kSettingsCount; }

void SettingsService::init() {
    // Nothing heavy: settings live in NVS and are read on demand. Bump generation
    // once so consumers apply the persisted state on first poll after boot.
    generation_ = 1;
}

const SettingDef* SettingsService::find(const char* key) const {
    if (!key) return nullptr;
    for (size_t i = 0; i < kSettingsCount; i++) {
        if (strcmp(kSettings[i].key, key) == 0) return &kSettings[i];
    }
    return nullptr;
}

bool SettingsService::get_bool(const char* key) const {
    const SettingDef* d = find(key);
    if (!d || d->type != SettingType::BOOL) return false;
    Preferences prefs;
    prefs.begin(d->ns, true);
    bool v = prefs.getBool(d->nvs_key, d->def_val != 0.0f);
    prefs.end();
    return v;
}

int SettingsService::get_int(const char* key) const {
    const SettingDef* d = find(key);
    if (!d || d->type != SettingType::INT) return 0;
    Preferences prefs;
    prefs.begin(d->ns, true);
    int v = prefs.getInt(d->nvs_key, static_cast<int>(d->def_val));
    prefs.end();
    return v;
}

float SettingsService::get_float(const char* key) const {
    const SettingDef* d = find(key);
    if (!d || d->type != SettingType::FLOAT) return 0.0f;
    Preferences prefs;
    prefs.begin(d->ns, true);
    float v = prefs.getFloat(d->nvs_key, d->def_val);
    prefs.end();
    return v;
}

// All setters write to NVS (flash) only when the value actually changes. This keeps
// a multi-field web save fast (only changed fields hit flash) and avoids needless
// generation bumps / runtime re-apply churn.
bool SettingsService::set_bool(const char* key, bool value) {
    const SettingDef* d = find(key);
    if (!d || d->type != SettingType::BOOL) return false;
    if (get_bool(key) == value) return true;  // unchanged
    Preferences prefs;
    prefs.begin(d->ns, false);
    prefs.putBool(d->nvs_key, value);
    prefs.end();
    generation_++;
    return true;
}

bool SettingsService::set_int(const char* key, int value) {
    const SettingDef* d = find(key);
    if (!d || d->type != SettingType::INT) return false;
    value = std::clamp(value, static_cast<int>(d->min_val), static_cast<int>(d->max_val));
    if (get_int(key) == value) return true;  // unchanged
    Preferences prefs;
    prefs.begin(d->ns, false);
    prefs.putInt(d->nvs_key, value);
    prefs.end();
    generation_++;
    return true;
}

bool SettingsService::set_float(const char* key, float value) {
    const SettingDef* d = find(key);
    if (!d || d->type != SettingType::FLOAT) return false;
    value = std::clamp(value, d->min_val, d->max_val);
    if (get_float(key) == value) return true;  // unchanged
    Preferences prefs;
    prefs.begin(d->ns, false);
    prefs.putFloat(d->nvs_key, value);
    prefs.end();
    generation_++;
    return true;
}

bool SettingsService::set_from_string(const char* key, const char* value) {
    const SettingDef* d = find(key);
    if (!d || !value) return false;
    switch (d->type) {
        case SettingType::BOOL: {
            // Accept "1"/"0", "true"/"false", "on"/"off"
            bool v = (strcmp(value, "1") == 0) || (strcasecmp(value, "true") == 0) ||
                     (strcasecmp(value, "on") == 0);
            return set_bool(key, v);
        }
        case SettingType::INT:
            return set_int(key, atoi(value));
        case SettingType::FLOAT:
            return set_float(key, atof(value));
    }
    return false;
}

size_t SettingsService::build_json(char* out, size_t out_len) const {
    if (!out || out_len == 0) return 0;
    size_t pos = 0;
    auto append = [&](const char* s) {
        while (*s && pos < out_len - 1) out[pos++] = *s++;
    };
    append("{\"settings\":{");
    for (size_t i = 0; i < kSettingsCount; i++) {
        const SettingDef& d = kSettings[i];
        const char* name = d.json_key ? d.json_key : d.key;
        char field[96];
        switch (d.type) {
            case SettingType::BOOL:
                snprintf(field, sizeof(field), "%s\"%s\":%s",
                         i == 0 ? "" : ",", name, get_bool(d.key) ? "true" : "false");
                break;
            case SettingType::INT:
                snprintf(field, sizeof(field), "%s\"%s\":%d",
                         i == 0 ? "" : ",", name, get_int(d.key));
                break;
            case SettingType::FLOAT:
                snprintf(field, sizeof(field), "%s\"%s\":%g",
                         i == 0 ? "" : ",", name, get_float(d.key));
                break;
        }
        append(field);
    }
    append("}}");
    out[pos < out_len ? pos : out_len - 1] = '\0';
    return pos;
}
