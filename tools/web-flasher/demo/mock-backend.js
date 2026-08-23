/* Mock backend for the public GitHub Pages preview of web/GrindByWeight.html.
 *
 * Overrides window.fetch and the standalone wifiConnectForm/wifiClearForm/
 * otaForm submissions with fixture data, so the page can be opened from a
 * static file host (no real grinder on the network) and still render fully.
 * Never referenced by the firmware; only injected into the generated
 * tools/web-flasher/demo/index.html by .github/workflows/deploy-web-flasher.yml.
 */
(function () {
  "use strict";

  var bootedAt = Date.now() - (7 * 3600 + 12 * 60) * 1000;

  var MOCK = {
    connected: true,
    ssid: "Kitchen-5G",
    ip: "192.168.1.42",
    host: "grindbyweight.local",
    mac: "A4:CF:12:9B:3E:11",
    rssi: -58,
    version: "1.4.2",
    build: "80",
    bleEnabled: true,
    bleConnected: false,
    calibrated: true,
    weight: 12.4,
    grindState: "Idle",
    grindMode: "Weight",
    otaActive: false,
    otaProgress: 0,
    settings: {
      wifi_startup: true,
      ble_startup: true,
      swipe_enabled: false,
      auto_start: false,
      auto_return: true,
      logging_enabled: true,
      grind_mode_index: 0,
      purge_mode_index: 1,
      purge_amount_g: 1.0,
      freshness_hours: 8,
      brightness_normal: 0.9,
      brightness_screensaver: 0.35,
    },
  };

  var NETWORKS = [
    { ssid: "Kitchen-5G", rssi: -52, secure: true },
    { ssid: "Kitchen-2G", rssi: -61, secure: true },
    { ssid: "CoffeeLab", rssi: -70, secure: true },
    { ssid: "Guest", rssi: -80, secure: false },
  ];

  function statusPayload() {
    var uptime = Math.floor((Date.now() - bootedAt) / 1000);
    return {
      status: MOCK.connected ? "Connected" : "Offline",
      mode: "CLIENT",
      ssid: MOCK.ssid,
      ip: MOCK.ip,
      host_url: "http://" + MOCK.host + "/",
      mac: MOCK.mac,
      connected: MOCK.connected,
      rssi_dbm: MOCK.rssi,
      setup_ap: false,
      version: MOCK.version,
      build: MOCK.build,
      uptime: uptime,
      heap_free: 168 * 1024,
      heap_total: 320 * 1024,
      reset_reason: "Power on",
      ble_enabled: MOCK.bleEnabled,
      ble_connected: MOCK.bleConnected,
      calibrated: MOCK.calibrated,
      weight: MOCK.weight,
      grind_state: MOCK.grindState,
      grind_mode: MOCK.grindMode,
      ota_active: MOCK.otaActive,
      ota_progress: MOCK.otaProgress,
    };
  }

  function settingsPayload() {
    return { settings: MOCK.settings };
  }

  function jsonResponse(obj) {
    return Promise.resolve(
      new Response(JSON.stringify(obj), {
        status: 200,
        headers: { "Content-Type": "application/json" },
      })
    );
  }

  var BOOL_KEYS = [
    "wifi_startup",
    "ble_startup",
    "swipe_enabled",
    "auto_start",
    "auto_return",
    "logging_enabled",
  ];

  function applySettingsUpdate(body) {
    var params = new URLSearchParams(body || "");
    params.forEach(function (value, key) {
      if (BOOL_KEYS.indexOf(key) >= 0) {
        MOCK.settings[key] = value === "1";
      } else if (key === "grind_mode") {
        MOCK.settings.grind_mode_index = Number(value);
      } else if (key === "purge_mode") {
        MOCK.settings.purge_mode_index = Number(value);
      } else if (key in MOCK.settings) {
        MOCK.settings[key] = Number(value);
      }
    });
  }

  var realFetch = window.fetch.bind(window);
  window.fetch = function (input, init) {
    var url = typeof input === "string" ? input : input.url;
    var path = url.split("?")[0];
    var method = ((init && init.method) || "GET").toUpperCase();

    if (path === "/api/status" && method === "GET") return jsonResponse(statusPayload());
    if (path === "/api/settings" && method === "GET") return jsonResponse(settingsPayload());
    if (path === "/api/settings" && method === "POST") {
      applySettingsUpdate(init && init.body);
      return jsonResponse({ ok: true });
    }
    if (path === "/api/wifi/scan" && method === "GET") return jsonResponse({ networks: NETWORKS });

    return realFetch(input, init);
  };

  document.addEventListener("DOMContentLoaded", function () {
    // The page's own forms are associated to their controls via the HTML
    // `form="..."` attribute, so selecting by the form element's `action`
    // still works regardless of where its controls physically render.
    var wifiForm = document.querySelector('form[action="/wifi"]');
    if (wifiForm) {
      wifiForm.addEventListener("submit", function (e) {
        e.preventDefault();
        var ssidField = document.getElementById("ssid");
        MOCK.ssid = (ssidField && ssidField.value) || MOCK.ssid;
        MOCK.connected = true;
        alert('Demo: would connect to "' + MOCK.ssid + '" and reload the page.');
      });
    }
    var clearForm = document.querySelector('form[action="/wifi/clear"]');
    if (clearForm) {
      clearForm.addEventListener("submit", function (e) {
        e.preventDefault();
        MOCK.connected = false;
        alert("Demo: would forget the saved network and reload the page.");
      });
    }
    var otaForm = document.querySelector('form[action="/ota"]');
    if (otaForm) {
      otaForm.addEventListener("submit", function (e) {
        e.preventDefault();
        alert("Demo: would upload firmware and reboot the grinder.");
      });
    }
  });
})();
