#pragma once

#include <Preferences.h>
#include <atomic>
#include <cstdint>
#include <cstddef>

/**
 * SettingsService - Single source of truth for user-configurable settings.
 *
 * Both the on-device menu (UI task) and the web interface (network task) read and
 * write settings exclusively through this service, so the two control surfaces can
 * never drift apart. The service owns:
 *   - the canonical registry of every setting (NVS namespace/key, type, default, range)
 *   - validated typed getters/setters that persist to NVS (Arduino Preferences)
 *   - JSON serialization for the web API (GET /api/settings)
 *   - a monotonically increasing `generation` counter that the UI task polls to apply
 *     runtime effects of changes made from another task (see UIManager::apply_runtime_settings)
 *
 * Threading: every accessor opens/closes its own Preferences handle (NVS has internal
 * locking), matching the existing code base. Setters only persist + bump `generation`;
 * they never touch LVGL or hardware, so they are safe to call from the network task.
 */

enum class SettingType : uint8_t { BOOL, INT, FLOAT };

struct SettingDef {
    const char* key;       // API/POST key used by the web form (e.g. "brightness_normal")
    const char* json_key;  // key emitted in GET JSON (defaults to `key` when nullptr)
    const char* ns;        // NVS namespace
    const char* nvs_key;   // NVS key within the namespace
    SettingType type;
    float def_val;         // default (interpreted per type)
    float min_val;         // clamp lower bound (INT/FLOAT)
    float max_val;         // clamp upper bound (INT/FLOAT)
};

class SettingsService {
public:
    void init();

    // Typed getters (read NVS, fall back to registered default)
    bool  get_bool(const char* key) const;
    int   get_int(const char* key) const;
    float get_float(const char* key) const;

    // Typed setters: validate + persist + bump generation. Return false on unknown key.
    bool set_bool(const char* key, bool value);
    bool set_int(const char* key, int value);
    bool set_float(const char* key, float value);

    // Generic setter from a string value (web form field). Parses per the setting's type.
    bool set_from_string(const char* key, const char* value);

    // Serialize all settings as {"settings":{...}} into `out`. Returns bytes written.
    size_t build_json(char* out, size_t out_len) const;

    // Bumped on every successful set(). UI task polls this to apply runtime effects.
    uint32_t generation() const { return generation_.load(); }

    // Registry access (used by the web layer if needed)
    static const SettingDef* registry();
    static size_t registry_count();

private:
    const SettingDef* find(const char* key) const;
    std::atomic<uint32_t> generation_{0};
};

extern SettingsService settings_service;
