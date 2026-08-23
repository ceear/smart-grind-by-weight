# WiFi & Web Interface

This document describes the WiFi connectivity and web-based configuration/status
interface added to the smart-grind-by-weight firmware. It covers the architecture,
the components involved, network behaviour, the settings model, the HTTP API, the
OTA flow, how to extend it, and known limitations.

---

## 1. Architecture overview

Networking is deliberately isolated from the real-time grinding path so that a slow,
missing, or misbehaving network can never affect grinding, the display, or touch input.

```
Core 0 (real-time)                 Core 1 (UI / connectivity)
┌────────────────────┐             ┌──────────────────────────────┐
│ WeightSampling (P4) │             │ UIRender (P2)                │
│ GrindControl   (P3) │             │ Bluetooth (P3)               │
└────────────────────┘             │ FileIO    (P1)               │
                                    │ Network   (P1)  <-- new      │
                                    └──────────────────────────────┘
```

* A dedicated **network task** (Core 1, lowest priority) services the WiFi state
  machine and the web server. Because it runs below the UI and Bluetooth tasks, even a
  blocking HTTP request cannot stall them; grinding and weighing live on Core 0 and are
  unaffected entirely.
* **WiFi and BLE run concurrently** using the ESP32-S3's built-in software coexistence
  (single 2.4 GHz radio, time-shared). No special configuration is required; BLE keeps
  its existing behaviour (auto-enabled at boot with a timeout).

### Why a synchronous web server?

The web UI is used occasionally for configuration/status by a single user, so
non-blocking concurrency adds no real value. The Arduino-core synchronous `WebServer`
is used because it needs **no external libraries** (avoiding AsyncTCP/ESPAsyncWebServer
version-compatibility risk) and uses less internal RAM (no extra TCP task). The blocking
behaviour is contained to the low-priority network task.

---

## 2. Components

| File | Responsibility |
|------|----------------|
| `src/network/wifi_manager.{h,cpp}` | Non-blocking WiFi lifecycle: OFF / CLIENT / SETUP_AP, event-driven connect, backoff reconnect, async scan, mDNS, credential storage |
| `src/network/web_server.{h,cpp}` | Synchronous HTTP server: serves the embedded UI, REST API, captive portal, web OTA upload |
| `src/network/web_assets.h` | Auto-generated gzip-compressed UI (PROGMEM); served from flash via `send_P` |
| `src/system/settings_service.{h,cpp}` | Single source of truth for all user settings (shared by device menu and web) |
| `src/config/network.h` | All network constants (AP SSID, timeouts, ports, task params) |
| `web/GrindByWeight.html` | Single-file production frontend (source for web_assets.h) — Status/History/Settings tabs, fork-derived visual design, History/live-grind/Profiles/GitHub-update/log-viewer are UI previews pending backend work |
| `tools/build-scripts/gen_web_assets.py` | Gzips the frontend into `web_assets.h` (PlatformIO pre-build step) |

The network task itself is created/managed by `TaskManager` alongside the existing tasks.

---

## 3. Network behaviour

### Modes
* **OFF** – radio off, no networking.
* **CLIENT** – station mode; connecting to or connected to a configured AP.
* **SETUP_AP** – temporary open access point + captive portal for first-time setup.

### Boot
`WiFiManager::init()` only *configures*; it never waits for a connection, so boot is
never delayed. If the `wifi_startup` setting is enabled it calls `enable()`, which
connects as a client when credentials exist, otherwise starts the setup AP.

### First-time setup
With no stored credentials, enabling WiFi starts the **setup AP**
(`GrindByWeight-Setup`, open). A DNS catch-all turns it into a captive portal, so any
URL opens the configuration page. After credentials are saved the device switches to
client mode automatically. An idle setup AP self-terminates after `NET_AP_TIMEOUT_MS`.

### Reconnection
On disconnect, the manager retries on a fixed interval (`NET_RECONNECT_INTERVAL_MS`)
without blocking. The UI, scale, grinder, display, and touch continue to operate
normally throughout.

### mDNS
When connected (or in AP mode) the device is reachable at
`http://<hostname>.local` (default `grindbyweight`).

---

## 4. State model

```
            enable() [has creds]            GOT_IP
  OFF ───────────────────────────► CLIENT ─────────► CLIENT (connected)
   ▲  └─ enable() [no creds] ─► SETUP_AP                 │
   │                              │  creds saved         │ DISCONNECTED
   │        AP timeout (no creds) │  (set_credentials)   ▼
   └──────────────────────────────┘ ──────────────► CLIENT (reconnecting)
                                     disable() ─► OFF
```

Transitions are driven by `WiFi.onEvent()` callbacks plus the periodic `handle()`
(reconnect backoff, AP timeout, async-scan draining).

---

## 5. Persistent settings

All user settings are owned by **`SettingsService`** so the on-device menu and the web
interface always read/write the same values — there is no duplicated configuration
logic. Each setting maps to an existing NVS namespace/key (no migration needed).

| API key | NVS namespace | NVS key | Type | Default | Range |
|---------|---------------|---------|------|---------|-------|
| `ble_startup` | bluetooth | startup | bool | true | – |
| `wifi_enabled` | wifi | enabled | bool | false | – |
| `wifi_startup` | wifi | autostart | bool | false | – |
| `logging_enabled` | logging | enabled | bool | false | – |
| `swipe_enabled` | swipe | enabled | bool | false | – |
| `auto_start` | autogrind | auto_start | bool | false | – |
| `auto_return` | autogrind | auto_return | bool | false | – |
| `grind_mode` | grinder | grind_mode | int | 0 (Weight) | 0–1 |
| `purge_mode` | grinder | grinder_mode | int | 1 (Purge) | 0–1 |
| `purge_amount_g` | grinder | grinder_amount_g | float | 1.0 | 0.1–2.5 |
| `freshness_hours` | grinder | freshness_hrs | float | 8.0 | 0.5–48 |
| `brightness_normal` | brightness | normal | float | 1.0 | 0.15–1.0 |
| `brightness_screensaver` | brightness | screensaver | float | 0.35 | 0.15–1.0 |

WiFi credentials (SSID/password/hostname) are stored as strings in the `wifi` namespace
by `WiFiManager` (they are not numeric settings).

> **NVS key length:** Arduino `Preferences`/NVS keys must be ≤ 15 characters or the
> write is silently rejected (`KEY_TOO_LONG`). Keep `nvs_key` short when adding settings.

### Cross-task application (no LVGL from the network task)
Web setting writes only persist to NVS and bump a `generation` counter. The **UI task**
polls this counter in `UIManager::update()` and calls `apply_runtime_settings()` to
apply runtime effects (brightness, grind mode, auto-actions) and refresh menu widgets.
This guarantees the network task never touches LVGL or the display directly. On-device
menu changes go through the same `SettingsService` setters and apply immediately (they
already run on the UI task), so both surfaces yield identical results.

---

## 6. HTTP API

All `/api/*` responses are `application/json`.

| Method | Path | Purpose |
|--------|------|---------|
| GET | `/` | Embedded UI (gzip, served from flash) |
| GET | `/api/status` | Full device status (network, system, Bluetooth, scale, grinder, OTA) |
| GET | `/api/settings` | `{"settings":{…}}` of all settings |
| POST | `/api/settings` | `application/x-www-form-urlencoded`; applies each known field |
| GET | `/api/wifi/scan` | `{"networks":[{ssid,rssi,secure}…]}` (cached; triggers async scan) |
| POST | `/wifi` | Native form (`ssid`,`password`) → save + connect, redirect `/` |
| POST | `/wifi/clear` | Native form → forget credentials, redirect `/` |
| POST | `/ota` | Native form, file field `firmware` → full-image OTA |

In setup-AP mode, unknown paths redirect to `/` (captive portal).

### `/api/status` fields
`status, mode, ssid, ip, host_url, mac, connected, rssi_dbm, setup_ap, version, build,
uptime, heap_free, heap_total, reset_reason, ble_enabled, ble_connected, calibrated,
weight, grind_state, grind_mode, ota_active, ota_progress`.

---

## 7. OTA flow (web)

The current full firmware image (~2.1 MB) is larger than the 2 MB `patch` staging
partition, and the Arduino global `Update` object is disabled (`NO_GLOBAL_UPDATE`).
Web OTA therefore writes the uploaded `.bin` **directly to the next OTA partition**
via `esp_ota_ops`, reusing the existing OTA safety wrapping in `OTAHandler`:

1. `begin_web_ota()` – pick `esp_ota_get_next_update_partition()`, extend the task
   watchdog, **suspend the real-time hardware tasks**, `esp_ota_begin(OTA_SIZE_UNKNOWN)`.
2. `write_web_ota()` – stream each upload chunk with `esp_ota_write()`.
3. `end_web_ota()` – `esp_ota_end()` + `esp_ota_set_boot_partition()`.
4. The HTTP handler sends a confirmation page, flushes it, then reboots into the new image.

On any error the upload is aborted (`esp_ota_abort`) and the hardware tasks resume.
While OTA is active, `BluetoothManager::is_updating()` is true, so the main loop keeps
the hardware tasks suspended and a concurrent BLE OTA is rejected.

---

## 8. Extensibility

* **New setting** – add one row to the registry in `settings_service.cpp` (key,
  namespace, NVS key, type, default, range). It is then automatically included in
  `GET /api/settings` and accepted by `POST /api/settings`. Add a control to
  `web/GrindByWeight.html` referencing the same key, and (if it needs an immediate
  runtime effect) handle it in `UIManager::apply_runtime_settings()`.
* **New web endpoint** – add a route in `WebServerManager::register_routes()`.
* **Frontend changes** – edit `web/GrindByWeight.html`; the pre-build step regenerates
  `web_assets.h` automatically (also run `python3 tools/build-scripts/gen_web_assets.py`
  manually and commit the result).

---

## 9. Known limitations

* SSID/password entry is web-only; the device WiFi page shows status and offers
  enable/startup toggles plus "start setup AP" / "forget network" actions.
* No HTTPS (embedded device on a local network). No web authentication.
* During a web OTA upload the synchronous server is busy for the duration of the
  transfer; `/api/status` polling pauses until it completes (the browser's own upload
  progress bar covers this).
* Simultaneous heavy BLE transfer and WiFi traffic share one radio, so throughput is
  reduced when both are active.

## 10. Frontend preview sections

The web UI (`web/GrindByWeight.html`) presents several fork-inspired sections that are visually complete but not yet backed by firmware functionality. Each is marked with a "Preview" badge in the UI:

* **Status → Dose picker, live grind chart, remote start** — no command path into `GrindController` exists (`docs/ARCHITECTURE_RULES.md` R16); the play button shows a notice instead of sending a command.
* **History** — `GrindLogger` already persists per-session binary data on-device (`src/logging/grind_logging.h`), but no `/api/v1/history*` endpoints exist yet to serve it; the panel shows fixture data.
* **Settings → Profiles** — `ProfileController` already stores Single/Double/Custom weight/time presets, but no web endpoint reads/writes it yet; fields are shown disabled with example values.
* **Settings → Display → screensaver toggle** — no corresponding `SettingsService` entry yet.
* **Settings → System & updates → diagnostic log / GitHub auto-update** — neither a log ring-buffer endpoint nor a GitHub-release update flow exists.

Wiring any of these up is a separate, explicit follow-up (each touches `src/` and needs its own architecture-rule review, particularly R13 for GitHub-OTA's TLS/cert-bundle dependency).
