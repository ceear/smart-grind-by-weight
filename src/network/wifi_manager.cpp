#include "wifi_manager.h"
#include <Preferences.h>
#include <ESPmDNS.h>
#include "../config/constants.h"
#include "../system/settings_service.h"
#include "../logging/grind_logging.h"

WiFiManager wifi_manager;
WiFiManager* WiFiManager::instance_ = nullptr;

void WiFiManager::init() {
    // Lean: only load configuration. Crucially this does NOT touch any WiFi/Network
    // API, because registering events / starting the radio pulls in the lwIP TCP/IP
    // stack and netif (tens of KB of internal DRAM). Doing that before the FreeRTOS
    // task stacks are allocated can starve task creation (BLE is already up). The
    // radio is prepared lazily on first enable, and autostart is deferred until after
    // the tasks exist via maybe_autostart().
    instance_ = this;
    load_config();
}

void WiFiManager::ensure_radio_prepared() {
    if (radio_prepared_) return;
    radio_prepared_ = true;
    // Register the event handler once; events drive connect/disconnect/IP handling.
    WiFi.onEvent(on_wifi_event);
    WiFi.setAutoReconnect(true);
    WiFi.persistent(false);  // We manage credentials in our own NVS namespace
}

void WiFiManager::maybe_autostart() {
    // Called after the FreeRTOS tasks are created, so bringing up the (memory-heavy)
    // network stack here cannot break task creation.
    if (settings_service.get_bool("wifi_startup")) {
        enable();
    }
}

void WiFiManager::load_config() {
    Preferences prefs;
    prefs.begin(NET_NVS_NAMESPACE, true);
    ssid_ = prefs.getString(NET_NVS_KEY_SSID, "");
    pass_ = prefs.getString(NET_NVS_KEY_PASS, "");
    hostname_ = prefs.getString(NET_NVS_KEY_HOSTNAME, NET_DEFAULT_HOSTNAME);
    prefs.end();
    if (hostname_.isEmpty()) hostname_ = NET_DEFAULT_HOSTNAME;
}

bool WiFiManager::has_credentials() const {
    return ssid_.length() > 0;
}

void WiFiManager::enable() {
    if (has_credentials()) {
        connect_client();
    } else {
        start_setup_ap();
    }
}

void WiFiManager::disable() {
    LOG_BLE("[WiFi] Disabling\n");
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    mode_ = Mode::OFF;
    mdns_started_ = false;
    connected_ = false;
    cached_ip_[0] = '\0';
}

void WiFiManager::connect_client(bool keep_ap) {
    ensure_radio_prepared();
    LOG_BLE("[WiFi] Connecting to '%s'%s...\n", ssid_.c_str(), keep_ap ? " (keeping setup AP up)" : "");
    mode_ = Mode::CLIENT;
    mdns_started_ = false;
    ever_connected_ = false;
    connected_ = false;
    cached_ip_[0] = '\0';
    ap_kept_during_connect_ = keep_ap;
    client_start_ms_ = millis();
    WiFi.setAutoReconnect(true);  // re-enable (setup AP disables it for stability)
    // When invoked from the web setup flow we keep the soft-AP running (AP_STA) so the
    // user's browser never loses its connection while the device joins their network.
    // The AP is dropped once STA actually connects (see on_wifi_event GOT_IP).
    if (keep_ap) {
        WiFi.mode(WIFI_AP_STA);
        const char* pass = (sizeof(NET_AP_PASSWORD) > 1) ? NET_AP_PASSWORD : nullptr;
        WiFi.softAP(NET_AP_SSID_PREFIX, pass, NET_AP_CHANNEL, 0, NET_AP_MAX_CLIENTS);
    } else {
        WiFi.mode(WIFI_STA);
    }
    WiFi.setHostname(hostname_.c_str());
    WiFi.begin(ssid_.c_str(), pass_.c_str());
    last_reconnect_attempt_ms_ = millis();
}

void WiFiManager::start_setup_ap() {
    ensure_radio_prepared();
    LOG_BLE("[WiFi] Starting setup AP '%s'\n", NET_AP_SSID_PREFIX);
    mode_ = Mode::SETUP_AP;
    mdns_started_ = false;
    // AP_STA (not AP) so station scanning still works while the captive portal is up.
    // But the STA must stay IDLE: with stored credentials + auto-reconnect it would
    // keep trying to associate in the background, hopping channels and destabilising
    // the AP (clients drop). Disable auto-reconnect and clear the driver STA config so
    // the AP is rock-solid; scanning re-enables the STA briefly on demand.
    WiFi.setAutoReconnect(false);
    WiFi.mode(WIFI_AP_STA);
    WiFi.disconnect(false /*keep radio on*/, true /*erase driver AP config*/);
    const char* pass = (sizeof(NET_AP_PASSWORD) > 1) ? NET_AP_PASSWORD : nullptr;
    WiFi.softAP(NET_AP_SSID_PREFIX, pass, NET_AP_CHANNEL, 0, NET_AP_MAX_CLIENTS);
    connected_ = false;
    strncpy(cached_ip_, WiFi.softAPIP().toString().c_str(), sizeof(cached_ip_) - 1);  // AP IP static once up
    setup_ap_started_ms_ = millis();
    start_mdns();
}

void WiFiManager::set_credentials(const String& ssid, const String& pass) {
    // Persist only; the actual (radio-disrupting) switch to client mode is deferred
    // via request_connect() so the HTTP response can be delivered first.
    ssid_ = ssid;
    pass_ = pass;
    Preferences prefs;
    prefs.begin(NET_NVS_NAMESPACE, false);
    prefs.putString(NET_NVS_KEY_SSID, ssid_);
    prefs.putString(NET_NVS_KEY_PASS, pass_);
    prefs.end();
    LOG_BLE("[WiFi] Stored new credentials for '%s'\n", ssid_.c_str());
}

void WiFiManager::request_connect(bool keep_ap) {
    connect_keep_ap_ = keep_ap;
    pending_connect_ = true;
}

void WiFiManager::clear_credentials() {
    ssid_ = "";
    pass_ = "";
    Preferences prefs;
    prefs.begin(NET_NVS_NAMESPACE, false);
    prefs.remove(NET_NVS_KEY_SSID);
    prefs.remove(NET_NVS_KEY_PASS);
    prefs.end();
    LOG_BLE("[WiFi] Credentials cleared\n");
    if (mode_ != Mode::OFF) {
        start_setup_ap();
    }
}

void WiFiManager::start_mdns() {
    if (mdns_started_) return;
    if (MDNS.begin(hostname_.c_str())) {
        MDNS.addService("http", "tcp", NET_HTTP_PORT);
        mdns_started_ = true;
        LOG_BLE("[WiFi] mDNS responder started: http://%s.local\n", hostname_.c_str());
    }
}

void WiFiManager::handle() {
    // Deferred client connect (requested by the web /wifi handler) so the HTTP
    // response is delivered before switching mode tears down the setup AP.
    if (pending_connect_) {
        pending_connect_ = false;
        connect_client(connect_keep_ap_);
    }

    switch (mode_) {
        case Mode::CLIENT:
            if (connected_) {
                start_mdns();  // idempotent
            } else if (!ever_connected_ &&
                       (millis() - client_start_ms_ >= NET_CONNECT_GRACE_MS)) {
                // First connection never succeeded within the grace period (e.g. wrong
                // password / AP out of range). Fall back to the setup AP so the user is
                // not locked out and can reconfigure.
                LOG_BLE("[WiFi] Initial connect to '%s' failed; falling back to setup AP\n",
                        ssid_.c_str());
                start_setup_ap();
            } else {
                // Non-blocking reconnect with a fixed backoff interval.
                uint32_t now = millis();
                if (now - last_reconnect_attempt_ms_ >= NET_RECONNECT_INTERVAL_MS) {
                    last_reconnect_attempt_ms_ = now;
                    LOG_BLE("[WiFi] Reconnect attempt to '%s'\n", ssid_.c_str());
                    WiFi.reconnect();
                }
            }
            break;

        case Mode::SETUP_AP:
            // Leave an idle setup AP after the timeout so the radio doesn't stay up
            // forever; fall back to a client attempt if credentials now exist.
            if (millis() - setup_ap_started_ms_ >= NET_AP_TIMEOUT_MS) {
                if (has_credentials()) {
                    connect_client();
                } else {
                    disable();
                }
            }
            break;

        case Mode::OFF:
        default:
            break;
    }

    // Drain a completed async scan into our own cache so the WiFi buffer can be freed.
    if (scan_in_progress_) {
        int n = WiFi.scanComplete();
        if (n >= 0) {
            scan_result_count_ = 0;
            for (int i = 0; i < n && scan_result_count_ < NET_SCAN_CACHE_MAX; i++) {
                ScanEntry& e = scan_results_[scan_result_count_];
                strncpy(e.ssid, WiFi.SSID(i).c_str(), sizeof(e.ssid) - 1);
                e.ssid[sizeof(e.ssid) - 1] = '\0';
                if (e.ssid[0] == '\0') continue;  // skip hidden/empty SSIDs
                e.rssi = WiFi.RSSI(i);
                e.secure = (WiFi.encryptionType(i) != WIFI_AUTH_OPEN);
                scan_result_count_++;
            }
            WiFi.scanDelete();
            scan_in_progress_ = false;
            LOG_BLE("[WiFi] Scan complete: %d networks\n", scan_result_count_);
        } else if (n == WIFI_SCAN_FAILED) {
            scan_in_progress_ = false;
        }
    }
}

void WiFiManager::request_scan() {
    if (mode_ == Mode::OFF) return;
    uint32_t now = millis();
    if (scan_in_progress_ || (now - last_scan_request_ms_ < NET_SCAN_MIN_INTERVAL_MS)) return;
    last_scan_request_ms_ = now;
    scan_in_progress_ = true;
    WiFi.scanNetworks(true /* async */, false /* show_hidden */);
}

String WiFiManager::scan_ssid(int i) const {
    if (i < 0 || i >= scan_result_count_) return String();
    return String(scan_results_[i].ssid);
}

int8_t WiFiManager::scan_rssi(int i) const {
    if (i < 0 || i >= scan_result_count_) return 0;
    return scan_results_[i].rssi;
}

bool WiFiManager::scan_secure(int i) const {
    if (i < 0 || i >= scan_result_count_) return false;
    return scan_results_[i].secure;
}

const char* WiFiManager::get_mode_string() const {
    switch (mode_) {
        case Mode::CLIENT:   return "Station";
        case Mode::SETUP_AP: return "AP";
        case Mode::OFF:
        default:             return "Off";
    }
}

String WiFiManager::get_ssid() const {
    if (mode_ == Mode::SETUP_AP) return String(NET_AP_SSID_PREFIX);
    return ssid_;
}

String WiFiManager::get_ip() const {
    // Event-cached (set on GOT_IP / start_setup_ap); avoids a WiFi driver call per query.
    return String(cached_ip_);
}

int8_t WiFiManager::get_rssi() const {
    return is_connected() ? (int8_t)WiFi.RSSI() : 0;
}

String WiFiManager::get_mac() const {
    return WiFi.macAddress();
}

void WiFiManager::on_wifi_event(WiFiEvent_t event) {
    if (!instance_) return;
    switch (event) {
        case ARDUINO_EVENT_WIFI_STA_GOT_IP:
            LOG_BLE("[WiFi] Connected, IP %s\n", WiFi.localIP().toString().c_str());
            instance_->ever_connected_ = true;
            instance_->connected_ = true;
            strncpy(instance_->cached_ip_, WiFi.localIP().toString().c_str(),
                    sizeof(instance_->cached_ip_) - 1);
            // If the setup AP was kept up during the connection attempt, drop it now
            // that the station link is established and switch to pure STA.
            if (instance_->ap_kept_during_connect_) {
                instance_->ap_kept_during_connect_ = false;
                WiFi.softAPdisconnect(true);
                WiFi.mode(WIFI_STA);
            }
            instance_->start_mdns();
            break;
        case ARDUINO_EVENT_WIFI_STA_DISCONNECTED:
            // Only meaningful in client mode; the idle STA in setup-AP mode can emit
            // spurious disconnects which would otherwise spam the log and confuse status.
            instance_->connected_ = false;
            if (instance_->mode_ == Mode::CLIENT) {
                LOG_BLE("[WiFi] Disconnected\n");
                instance_->mdns_started_ = false;
                instance_->cached_ip_[0] = '\0';
            }
            break;
        default:
            break;
    }
}
