#pragma once

// UI source files include Arduino.h for the device build. The 3 screens this
// sim compiles (ready_screen.cpp, grinding_screen_arc.cpp,
// grinding_screen_chart.cpp) and ui_helpers.cpp need only these two symbols
// from it — verified by grep across all 4 files (and their config/logging.h
// include chain, where Serial/millis are actually used) before writing this
// shim; do not add anything speculative here. If a future file needs more,
// add it then, and re-verify the rest of the surface is still this small.

#include <cstdint>
#include <cstdio>
#include <chrono>

inline unsigned long millis() {
    using namespace std::chrono;
    return static_cast<unsigned long>(
        duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

struct WebSimSerial {
    void println(const char* message) const { std::puts(message); }
    template <typename... Args>
    void printf(const char* format, Args... args) const { std::printf(format, args...); }
};

inline WebSimSerial Serial;

#include <string>
using String = std::string; // .length()/.c_str() - covers every use in menu_screen.cpp

// Stand-in for Arduino's Preferences (ESP32 NVS). Never persists anything;
// every getter returns its default parameter unchanged, matching how an
// unconfigured/first-boot NVS namespace would behave.
class Preferences {
public:
    bool begin(const char*, bool = false) { return true; }
    void end() {}
    float getFloat(const char*, float def = 0.0f) { return def; }
    bool getBool(const char*, bool def = false) { return def; }
    int getInt(const char*, int def = 0) { return def; }
    String getString(const char*, const char* def = "") { return String(def); }
    size_t putFloat(const char*, float) { return 0; }
    size_t putBool(const char*, bool) { return 0; }
    size_t putInt(const char*, int) { return 0; }
    size_t putString(const char*, const char*) { return 0; }
};
