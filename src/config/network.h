#pragma once

//==============================================================================
// NETWORK CONFIGURATION CONSTANTS
//==============================================================================
// WiFi + web interface parameters. All values use the NET_ prefix. Networking is
// intentionally decoupled from the real-time grind/render path: a non-blocking WiFi
// state machine and a synchronous web server are serviced by a dedicated low-priority
// task on Core 1 (see network_task / WiFiManager / WebServerManager).

//------------------------------------------------------------------------------
// ACCESS POINT (first-time setup / re-configuration)
//------------------------------------------------------------------------------
#define NET_AP_SSID_PREFIX "GrindByWeight-Setup"   // Setup AP SSID (open network for captive portal)
#define NET_AP_PASSWORD ""                          // Empty = open AP so no companion app is needed
#define NET_AP_CHANNEL 1
#define NET_AP_MAX_CLIENTS 2
#define NET_AP_TIMEOUT_MS 300000UL                  // Auto-leave idle setup AP after 5 minutes

//------------------------------------------------------------------------------
// CLIENT (station) MODE
//------------------------------------------------------------------------------
#define NET_DEFAULT_HOSTNAME "grindbyweight"        // mDNS hostname -> http://grindbyweight.local
#define NET_RECONNECT_INTERVAL_MS 10000UL           // Retry interval while disconnected (non-blocking)
#define NET_CONNECT_GRACE_MS 30000UL                // Time to wait for first association before falling back to setup AP

//------------------------------------------------------------------------------
// SCAN
//------------------------------------------------------------------------------
#define NET_SCAN_CACHE_MAX 16                        // Max cached scan results exposed to the web API
#define NET_SCAN_MIN_INTERVAL_MS 5000UL             // Throttle: ignore scan requests faster than this

//------------------------------------------------------------------------------
// WEB SERVER
//------------------------------------------------------------------------------
#define NET_HTTP_PORT 80
#define NET_DNS_PORT 53                              // Captive-portal DNS catch-all (setup AP only)
#define NET_STATUS_JSON_MAX_BYTES 768
#define NET_SETTINGS_JSON_MAX_BYTES 768

//------------------------------------------------------------------------------
// NETWORK TASK (Core 1)
//------------------------------------------------------------------------------
#define NET_TASK_STACK_SIZE 8192                     // Generous: web handlers + OTA upload run here
#define NET_TASK_PRIORITY 1                          // Low: below UI/BLE so a blocking request never stalls them
#define NET_TASK_CORE 1
#define NET_TASK_INTERVAL_MS 10                      // Poll cadence for handleClient()/WiFi servicing

//------------------------------------------------------------------------------
// NVS storage (credentials live outside SettingsService as they are strings)
//------------------------------------------------------------------------------
#define NET_NVS_NAMESPACE "wifi"
#define NET_NVS_KEY_SSID "ssid"
#define NET_NVS_KEY_PASS "pass"
#define NET_NVS_KEY_HOSTNAME "hostname"
// Boolean flags wifi_enabled / wifi_startup are owned by SettingsService (namespace "wifi").
