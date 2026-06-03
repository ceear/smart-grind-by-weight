#pragma once

#include <WebServer.h>
#include <DNSServer.h>
#include "../config/constants.h"

/**
 * WebServerManager - Synchronous HTTP server for the configuration/status web UI.
 *
 * Uses the Arduino-core synchronous WebServer (no external dependencies). It is
 * serviced from the dedicated low-priority network task (Core 1) via handle(), so a
 * blocking request can never stall UI/BLE; the grind/weight path lives on Core 0.
 *
 * Routes and embedded assets are added incrementally; in setup-AP mode a DNS
 * catch-all turns the device into a captive portal.
 */
class WebServerManager {
public:
    void begin();
    void handle();   // Call from the network task
    bool is_running() const { return running_; }

private:
    void register_routes();

    WebServer server_{NET_HTTP_PORT};
    DNSServer dns_;
    bool running_ = false;
    bool dns_active_ = false;
    bool ota_upload_ok_ = false;  // Set by the OTA upload handler, read by the completion handler
};

extern WebServerManager web_server;
