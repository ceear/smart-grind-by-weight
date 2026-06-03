#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include "../config/constants.h"

/**
 * WiFiManager - Non-blocking WiFi lifecycle for the coffee scale.
 *
 * Design goals (see plan): never block boot or the real-time path. init() only
 * configures and (optionally) kicks off an association; it never waits. All state
 * transitions are driven by WiFi events plus a periodic handle() called from the
 * dedicated low-priority network task on Core 1. BLE keeps running in parallel
 * (ESP32-S3 software coexistence).
 *
 * Modes:
 *   OFF      - radio off, no networking
 *   CLIENT   - station mode, connecting to / connected to a configured AP
 *   SETUP_AP - temporary soft-AP + captive portal for first-time configuration
 *
 * Credentials (SSID/password/hostname) are stored as strings in NVS namespace
 * "wifi". The boolean flags wifi_enabled / wifi_startup are owned by SettingsService.
 */
class WiFiManager {
public:
    enum class Mode { OFF, CLIENT, SETUP_AP };

    void init();                 // Read config only (no WiFi API). Non-blocking, lean.
    void maybe_autostart();      // Start WiFi if wifi_startup is set. Call AFTER tasks are created.
    void handle();               // Service reconnect/AP-timeout/scan. Call from network task.

    // Lifecycle control (safe to call from UI or network task)
    void enable();               // Turn WiFi on: CLIENT if credentials exist, else SETUP_AP
    void disable();              // Turn WiFi fully off
    void start_setup_ap();       // Force the setup access point
    void set_credentials(const String& ssid, const String& pass); // Persist credentials (no connect)
    void request_connect(bool keep_ap = false); // Deferred connect on next handle(); keep_ap leaves the setup AP up
    void clear_credentials();    // Erase credentials -> SETUP_AP (if enabled)

    // Async scan
    void request_scan();         // Kick off a non-blocking scan (throttled)
    int  scan_count() const { return scan_result_count_; }
    String scan_ssid(int i) const;
    int8_t scan_rssi(int i) const;
    bool scan_secure(int i) const;

    // Status accessors (cheap; for /api/status and the device WiFi page)
    Mode get_mode() const { return mode_; }
    const char* get_mode_string() const;
    bool is_enabled() const { return mode_ != Mode::OFF; }
    // Cheap, event-driven status (no WiFi driver calls) so it is safe to query every
    // UI frame (status icon, menu) without stalling the render task.
    bool is_connected() const { return mode_ == Mode::CLIENT && connected_; }
    bool is_setup_ap() const { return mode_ == Mode::SETUP_AP; }
    String get_ssid() const;
    String get_ip() const;
    String get_hostname() const { return hostname_; }
    int8_t get_rssi() const;
    String get_mac() const;
    bool has_credentials() const;

private:
    void connect_client(bool keep_ap = false);
    void start_mdns();
    void load_config();
    void ensure_radio_prepared();  // Lazily register events / radio flags on first use
    static void on_wifi_event(WiFiEvent_t event);

    Mode mode_ = Mode::OFF;
    String ssid_;
    String pass_;
    String hostname_ = NET_DEFAULT_HOSTNAME;

    bool radio_prepared_ = false;
    bool mdns_started_ = false;
    // Event-driven status cache (updated only in on_wifi_event / mode changes), so the
    // hot-path getters never call into the WiFi driver. cached_ip_ is a fixed buffer
    // (not String) because it is written from the WiFi event task and read from the UI/
    // network tasks; a fixed char[] avoids a cross-task String reallocation race.
    volatile bool connected_ = false;
    char cached_ip_[16] = {0};
    bool pending_connect_ = false;   // Deferred client-connect request from the web handler
    bool connect_keep_ap_ = false;   // For the deferred connect: keep the setup AP up during the attempt
    bool ap_kept_during_connect_ = false; // AP is up alongside STA; drop it once STA connects
    bool ever_connected_ = false;    // True once a STA connection succeeded (gates AP fallback)
    uint32_t client_start_ms_ = 0;   // When the current client attempt began
    uint32_t last_reconnect_attempt_ms_ = 0;
    uint32_t setup_ap_started_ms_ = 0;
    uint32_t last_scan_request_ms_ = 0;
    bool scan_in_progress_ = false;

    // Cached scan results (copied out of the WiFi scan buffer so it can be freed)
    struct ScanEntry { char ssid[33]; int8_t rssi; bool secure; };
    ScanEntry scan_results_[NET_SCAN_CACHE_MAX];
    int scan_result_count_ = 0;

    static WiFiManager* instance_;
};

extern WiFiManager wifi_manager;
