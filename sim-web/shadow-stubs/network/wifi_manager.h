#pragma once
#include <Arduino.h> // for the String shim (angle-bracket: resolves via the
                      // "platform" -I dir regardless of which directory this
                      // stub is compiled from)

// Stand-in for src/network/wifi_manager.h - the real header pulls in
// ESP32's <WiFi.h>. Global singleton, matching the real file's pattern
// (menu_screen.cpp calls wifi_manager.is_enabled() etc. on the global, not
// a pointer).
class WiFiManager {
public:
    bool is_enabled() const { return true; }
    bool is_connected() const { return true; }
    bool is_setup_ap() const { return false; }
    const char* get_mode_string() const { return "Client"; }
    String get_ssid() const { return "Demo-Network"; }
    String get_ip() const { return "192.168.1.42"; }
};
inline WiFiManager wifi_manager;
