#include "web_server.h"
#include "wifi_manager.h"
#include "web_assets.h"
#include "../config/constants.h"
#include "../config/build_info.h"
#include "../system/settings_service.h"
#include "../hardware/hardware_manager.h"
#include "../hardware/WeightSensor.h"
#include "../controllers/grind_controller.h"
#include "../bluetooth/manager.h"
#include "../logging/grind_logging.h"
#include <esp_system.h>

WebServerManager web_server;

// Global instances owned by main.cpp; accessed read-only here for status reporting.
extern HardwareManager hardware_manager;
extern GrindController grind_controller;
extern BluetoothManager g_bluetooth_manager;

static const char* reset_reason_string() {
    switch (esp_reset_reason()) {
        case ESP_RST_POWERON:   return "Power-on";
        case ESP_RST_EXT:       return "External";
        case ESP_RST_SW:        return "Software";
        case ESP_RST_PANIC:     return "Panic";
        case ESP_RST_INT_WDT:   return "Int WDT";
        case ESP_RST_TASK_WDT:  return "Task WDT";
        case ESP_RST_WDT:       return "WDT";
        case ESP_RST_DEEPSLEEP: return "Deep sleep";
        case ESP_RST_BROWNOUT:  return "Brownout";
        default:                return "Unknown";
    }
}

void WebServerManager::begin() {
    if (running_) return;
    register_routes();
    server_.begin();
    running_ = true;
    LOG_BLE("[Web] HTTP server started on port %d\n", NET_HTTP_PORT);
}

void WebServerManager::handle() {
    // Start the HTTP server lazily, only once WiFi has brought up the TCP/IP stack.
    // Opening a listening socket before that asserts (lwIP not initialized).
    if (!running_) {
        if (wifi_manager.is_connected() || wifi_manager.is_setup_ap()) {
            begin();
        }
        return;
    }

    // Captive-portal DNS catch-all only while the setup AP is up.
    if (wifi_manager.is_setup_ap()) {
        if (!dns_active_) {
            dns_.start(NET_DNS_PORT, "*", WiFi.softAPIP());
            dns_active_ = true;
        }
        dns_.processNextRequest();
    } else if (dns_active_) {
        dns_.stop();
        dns_active_ = false;
    }

    server_.handleClient();
}

void WebServerManager::register_routes() {
    // --- Index page: gzip HTML served straight from flash (no RAM copy) ---
    server_.on("/", HTTP_GET, [this]() {
        server_.sendHeader("Content-Encoding", "gzip");
        server_.sendHeader("Cache-Control", "no-cache");
        server_.send_P(200, "text/html", reinterpret_cast<const char*>(WEB_INDEX_HTML_GZ),
                       WEB_INDEX_HTML_GZ_LEN);
    });

    // --- Device status ---
    server_.on("/api/status", HTTP_GET, [this]() {
        char ip_host[64];
        snprintf(ip_host, sizeof(ip_host), "%s.local", wifi_manager.get_hostname().c_str());

        WeightSensor* scale = hardware_manager.get_weight_sensor();
        float weight = scale ? scale->get_instant_weight() : 0.0f;
        bool calibrated = scale ? scale->is_calibrated() : false;
        bool grinding = grind_controller.is_active();
        unsigned long uptime_s = millis() / 1000;
        const char* gmode = settings_service.get_int("grind_mode") == 1 ? "Time" : "Weight";

        char buf[NET_STATUS_JSON_MAX_BYTES];
        snprintf(buf, sizeof(buf),
            "{"
            "\"status\":\"%s\",\"mode\":\"%s\",\"ssid\":\"%s\",\"ip\":\"%s\","
            "\"host_url\":\"%s\",\"mac\":\"%s\",\"connected\":%s,\"rssi_dbm\":%d,\"setup_ap\":%s,"
            "\"version\":\"%s\",\"build\":%d,\"uptime\":%lu,\"heap_free\":%u,\"heap_total\":%u,"
            "\"reset_reason\":\"%s\","
            "\"ble_enabled\":%s,\"ble_connected\":%s,"
            "\"calibrated\":%s,\"weight\":%.1f,\"grind_state\":\"%s\",\"grind_mode\":\"%s\","
            "\"ota_active\":%s,\"ota_progress\":%d"
            "}",
            wifi_manager.is_connected() ? "Connected" : (wifi_manager.is_setup_ap() ? "Setup mode" : (wifi_manager.is_enabled() ? "Connecting" : "Off")),
            wifi_manager.get_mode_string(),
            wifi_manager.get_ssid().c_str(),
            wifi_manager.get_ip().c_str(),
            ip_host,
            wifi_manager.get_mac().c_str(),
            wifi_manager.is_connected() ? "true" : "false",
            wifi_manager.get_rssi(),
            wifi_manager.is_setup_ap() ? "true" : "false",
            BUILD_FIRMWARE_VERSION,
            BUILD_NUMBER,
            uptime_s,
            (unsigned)ESP.getFreeHeap(),
            (unsigned)ESP.getHeapSize(),
            reset_reason_string(),
            g_bluetooth_manager.is_enabled() ? "true" : "false",
            g_bluetooth_manager.is_connected() ? "true" : "false",
            calibrated ? "true" : "false",
            weight,
            grinding ? "Grinding" : "Idle",
            gmode,
            g_bluetooth_manager.is_updating() ? "true" : "false",
            (int)g_bluetooth_manager.get_ota_progress());

        server_.send(200, "application/json", buf);
    });

    // --- Settings read ---
    server_.on("/api/settings", HTTP_GET, [this]() {
        char buf[NET_SETTINGS_JSON_MAX_BYTES];
        settings_service.build_json(buf, sizeof(buf));
        server_.send(200, "application/json", buf);
    });

    // --- Settings write (form-urlencoded) ---
    server_.on("/api/settings", HTTP_POST, [this]() {
        int applied = 0;
        for (int i = 0; i < server_.args(); i++) {
            if (settings_service.set_from_string(server_.argName(i).c_str(),
                                                 server_.arg(i).c_str())) {
                applied++;
            }
        }
        char buf[48];
        snprintf(buf, sizeof(buf), "{\"ok\":true,\"applied\":%d}", applied);
        server_.send(200, "application/json", buf);
    });

    // --- WiFi scan (returns cached results, refreshes for next call) ---
    server_.on("/api/wifi/scan", HTTP_GET, [this]() {
        wifi_manager.request_scan();
        String out = "{\"networks\":[";
        int n = wifi_manager.scan_count();
        for (int i = 0; i < n; i++) {
            if (i) out += ",";
            out += "{\"ssid\":\"";
            // Escape quotes/backslashes in SSID
            String ssid = wifi_manager.scan_ssid(i);
            for (size_t c = 0; c < ssid.length(); c++) {
                char ch = ssid[c];
                if (ch == '"' || ch == '\\') out += '\\';
                out += ch;
            }
            out += "\",\"rssi\":";
            out += wifi_manager.scan_rssi(i);
            out += ",\"secure\":";
            out += wifi_manager.scan_secure(i) ? "true" : "false";
            out += "}";
        }
        out += "]}";
        server_.send(200, "application/json", out);
    });

    // --- WiFi credentials (native form submit -> redirect home) ---
    server_.on("/wifi", HTTP_POST, [this]() {
        String ssid = server_.arg("ssid");
        String pass = server_.arg("password");
        if (ssid.length() == 0) {
            server_.sendHeader("Location", "/");
            server_.send(303);
            return;
        }
        // Persist credentials and mark WiFi to start on boot so the device
        // reconnects automatically after a reboot.
        settings_service.set_bool("wifi_enabled", true);
        settings_service.set_bool("wifi_startup", true);
        wifi_manager.set_credentials(ssid, pass);

        // The setup AP is kept up during the connection attempt (AP_STA), so this
        // confirmation page reaches the browser reliably and the user is not dropped.
        String host = wifi_manager.get_hostname();
        String body = "<!doctype html><meta name=viewport content='width=device-width,initial-scale=1'>"
                      "<body style='font-family:sans-serif;padding:24px;line-height:1.5'>"
                      "<h2>Saved</h2><p>Connecting to <b>" + ssid + "</b>…</p>"
                      "<p>When connected, switch your phone/computer to <b>" + ssid + "</b> and open "
                      "<a href='http://" + host + ".local'>http://" + host + ".local</a></p>"
                      "<p>If the password was wrong, the setup network stays available so you can try again.</p>"
                      "</body>";
        server_.send(200, "text/html", body);

        // Connect on the next network-task cycle (deferred so this handler returns
        // first), keeping the setup AP up so the browser connection survives.
        delay(150);
        wifi_manager.request_connect(true);
    });

    server_.on("/wifi/clear", HTTP_POST, [this]() {
        wifi_manager.clear_credentials();
        server_.sendHeader("Location", "/");
        server_.send(303);
    });

    // --- Firmware update: full .bin streamed straight to the next OTA partition ---
    // The completion handler runs after the whole body is received; it sends the
    // response and then reboots so the new image is flushed before restart.
    server_.on("/ota", HTTP_POST,
        [this]() {
            if (ota_upload_ok_) {
                server_.send(200, "text/html",
                    "<!doctype html><meta name=viewport content='width=device-width'>"
                    "<body style='font-family:sans-serif;padding:24px'>"
                    "<h2>Update complete</h2><p>The grinder is restarting…</p></body>");
                delay(400);  // Give the TCP stack time to transmit the response
                esp_restart();
            } else {
                server_.send(500, "application/json", "{\"error\":\"firmware update failed\"}");
            }
        },
        [this]() {
            HTTPUpload& up = server_.upload();
            switch (up.status) {
                case UPLOAD_FILE_START:
                    ota_upload_ok_ = false;
                    LOG_BLE("[Web] OTA upload start: %s\n", up.filename.c_str());
                    g_bluetooth_manager.begin_web_ota();
                    break;
                case UPLOAD_FILE_WRITE:
                    if (g_bluetooth_manager.is_web_ota_active()) {
                        g_bluetooth_manager.write_web_ota(up.buf, up.currentSize);
                    }
                    break;
                case UPLOAD_FILE_END:
                    if (g_bluetooth_manager.is_web_ota_active()) {
                        ota_upload_ok_ = g_bluetooth_manager.end_web_ota();
                    }
                    break;
                case UPLOAD_FILE_ABORTED:
                    g_bluetooth_manager.abort_web_ota();
                    break;
            }
        });

    // --- Catch-all: captive portal redirect in setup AP, else 404 ---
    server_.onNotFound([this]() {
        if (wifi_manager.is_setup_ap()) {
            server_.sendHeader("Location", "/");
            server_.send(303);
        } else {
            server_.send(404, "text/plain", "Not found");
        }
    });
}
