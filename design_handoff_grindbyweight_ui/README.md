# Handoff: GrindByWeight WiFi configuration UI (ESP32)

## Overview
This is the configuration web UI served by a **GrindByWeight** coffee grinder running on an **ESP32**. A user connects to the device over WiFi (or its setup access point) and opens the page in a phone browser to: see connection status, join a WiFi network, tune grinding/display/behaviour settings, upload a screensaver image, and flash firmware (OTA).

The chosen design is the **bottom-bar navigation** ("Muster 2"): a single page split into 5 areas — **Status · WiFi · Grinding · Display · System** — with a fixed bottom tab bar.

## About the design file — READ THIS
Unlike a typical design handoff, the bundled `GrindByWeight.html` is **NOT just a reference mock — it is the actual production frontend, ready to ship as-is.** It is a single, fully self-contained HTML file:
- All CSS and JavaScript are inlined. **Zero external requests** — no CDN, no web fonts (system font stack only), no libraries/frameworks (vanilla JS).
- It is designed to be embedded directly in the firmware and served from the ESP32's web server.

**Your job (Claude Code) is to build the firmware/backend that serves this file and implements the HTTP API it calls** — not to rewrite the UI. Touch the HTML only if you need to (e.g. delete the demo block, see below). If you do edit it, **preserve every `id`, `name`, and form `action`/`method`** — the JS and the backend contract depend on them.

### The demo fallback
The `<script>` contains a clearly commented *"preview demo fallback"* block (`window.DEMO`, `MOCK_STATUS`, `MOCK_SETTINGS`). It only activates if `/api/*` is unreachable, so the page can be previewed without hardware. **On the real device it never fires.** You may delete the two `MOCK_*` constants and the `window.DEMO` branches to save ~700 bytes; the UI then simply shows "Loading…" until the API responds.

## Fidelity
**High-fidelity / production.** Final colors, typography, spacing, interactions, light/dark theming. Ship it.

---

## HTTP API contract (this is the important part)

The frontend talks to these endpoints. Implement all of them on the ESP32 web server (e.g. `ESPAsyncWebServer` or `WebServer`). All `/api/*` responses must be `Content-Type: application/json`.

### Serve the page
| Method | Path | Purpose |
|---|---|---|
| `GET` | `/` | Return `GrindByWeight.html` (ideally gzipped — see Embedding). |

### Status (polled every 5 s)
| Method | Path | Response |
|---|---|---|
| `GET` | `/api/status` | JSON status object (below). |

```jsonc
{
  "status": "Connected",        // string, free-text state shown verbatim
  "mode": "Station",            // string (e.g. Station / AP)
  "ssid": "BeanThere 5G",       // string, connected/known SSID ("" if none)
  "ip": "192.168.1.84",         // string
  "host_url": "grindbyweight.local", // string (mDNS host or URL)
  "mac": "A4:CF:12:9B:3E:77",   // string
  "connected": true,            // bool — drives the signal bars + pill
  "rssi_dbm": -58,              // int — bar count: >=-55→4, >=-65→3, >=-73→2, else 1
  "ota_active": false,          // bool
  "ota_url": "",                // string, shown when not OTA-active
  "ota_progress": 0,            // int 0..100, shown as "<n>%" when ota_active
  "build": "1421",             // string or int
  "version": "2.3.0",           // string
  "setup_ap": false             // bool — true when device is in its setup access-point mode
}
```
Behaviour notes:
- `setup_ap: true` → UI shows "Setup mode" pill (amber) and clears the SSID field.
- `connected: false && !setup_ap` → "Offline/Not connected" (red pill).

### Settings — read
| Method | Path | Response |
|---|---|---|
| `GET` | `/api/settings` | `{ "settings": { … } }` (a flat object without the `settings` wrapper is also accepted). |

```jsonc
{ "settings": {
  // booleans
  "wifi_startup": true, "logging_enabled": true, "swipe_enabled": false,
  "auto_start": true, "auto_return": true, "basket_detect": true,
  "screensaver_startup": true, "screensaver_sleep": false,
  // enums (integer index)
  "grind_mode_index": 0,   // 0 = Weight, 1 = Time
  "purge_mode_index": 1,   // 0 = Keep purge grinds, 1 = Remove purge grinds
  // numbers
  "purge_amount_g": 0.6,         // float, slider 0.1..2.5 step 0.1
  "freshness_hours": 12,         // float, slider 0.5..48 step 0.5
  "brightness_normal": 0.8,      // float 0.15..1.0 step 0.01
  "brightness_screensaver": 0.3, // float 0.15..1.0 step 0.01
  "basket_single_g": 7.5,        // float
  "basket_double_g": 14.0,       // float
  "basket_tolerance_g": 6,       // int, slider 1..30 step 1
  // info / read-only-ish
  "basket_configured": true,       // bool — drives the basket status text
  "screensaver_image": true,       // bool — is an image stored?
  "screensaver_image_bytes": 255360 // int — size of stored image
}}
```

### Settings — write
| Method | Path | Body | Response |
|---|---|---|---|
| `POST` | `/api/settings` | `application/x-www-form-urlencoded` | any 2xx JSON (UI re-fetches status+settings afterward). On error return non-2xx with `{"error":"…"}`. |

**Exact field names sent in the body** (⚠️ note the enum names differ from the JSON read keys):

- Booleans, sent as the strings `"1"` / `"0"`:
  `wifi_startup, logging_enabled, swipe_enabled, auto_start, auto_return, basket_detect, screensaver_startup, screensaver_sleep`
- Values, sent as strings:
  `grind_mode` (→ maps to `grind_mode_index`), `purge_mode` (→ `purge_mode_index`),
  `purge_amount_g, freshness_hours, brightness_normal, brightness_screensaver, basket_single_g, basket_double_g, basket_tolerance_g`

So the server must accept POST key `grind_mode`/`purge_mode` but return them as `grind_mode_index`/`purge_mode_index` in GET.

### Basket capture (tare current scale weight into a basket value)
| Method | Path | Response |
|---|---|---|
| `POST` | `/api/basket/capture/single` | `{ "settings": { … } }` with updated `basket_single_g` |
| `POST` | `/api/basket/capture/double` | `{ "settings": { … } }` with updated `basket_double_g` |

The UI re-renders all settings from the returned object, so return the full settings object (same shape as GET `/api/settings`).

### Screensaver image
| Method | Path | Body | Notes |
|---|---|---|---|
| `POST` | `/api/screensaver` | `multipart/form-data`, file field **`image`**, filename `screensaver.rgb565` | Raw framebuffer (see format). |
| `POST` | `/api/screensaver/clear` | — | Delete stored image. |

**Image format (already produced client-side — server just stores the bytes):**
- Dimensions: **280 × 456 px** (width × height). These are the `W`/`H` constants in the HTML; change both places if your panel differs.
- Pixel format: **RGB565, little-endian** (low byte first), 2 bytes/pixel.
- Total payload: 280 × 456 × 2 = **255,360 bytes**, no header.
- The browser already scales/crops the user's image to fill 280×456 (centered, `cover`) and converts to RGB565 before upload, so the server receives display-ready bytes.

### Native form POSTs (full-page submits, not fetch/JSON)
These are plain HTML `<form>` submits — respond with a redirect back to `/` or a small confirmation page.

| Method | Path | Fields |
|---|---|---|
| `POST` | `/wifi` | `ssid`, `password` |
| `POST` | `/wifi/clear` | — |
| `POST` | `/ota` | `multipart/form-data`, file field **`firmware`** (`.bin`) → standard ESP32 `Update` flow |

---

## Embedding the page in firmware
1. **Gzip it.** Raw HTML ≈ 32 KB; gzipped ≈ 7–8 KB. Serve with `Content-Encoding: gzip` and `Content-Type: text/html`.
2. **Store it** either as a `PROGMEM` byte array (e.g. via `xxd -i` of the `.html.gz`) or on **LittleFS/SPIFFS**.
3. **Minimal ESPAsyncWebServer sketch:**
   ```cpp
   // GET / -> gzipped HTML
   server.on("/", HTTP_GET, [](AsyncWebServerRequest *req){
     auto *res = req->beginResponse_P(200, "text/html", INDEX_HTML_GZ, INDEX_HTML_GZ_LEN);
     res->addHeader("Content-Encoding", "gzip");
     req->send(res);
   });
   // GET /api/status -> build JSON from live state (ArduinoJson)
   // GET /api/settings -> {"settings":{...}} from persisted config (Preferences/NVS)
   // POST /api/settings -> read form params (see field list), persist, return 200 JSON
   // POST /api/basket/capture/single|double -> read scale, store, return full settings JSON
   // POST /api/screensaver (Body/Upload handler, field "image") -> write 255360 bytes
   // POST /api/screensaver/clear -> erase
   // POST /wifi, /wifi/clear -> apply creds, redirect "/"
   // POST /ota -> Update.begin()/write()/end(), field "firmware"
   ```
4. **Resource notes:** the UI polls `GET /api/status` every 5 s and never re-polls settings on a timer (it only re-reads after a successful save/capture), so it won't stomp in-progress edits or hammer the chip. Keep `/api/status` cheap.
5. **Setup AP / captive portal:** when unprovisioned, run an AP and a DNS catch-all so the page opens automatically; report `setup_ap: true` from `/api/status`.

## Design tokens (for reference; already baked into the HTML)
- Accent: `#0d96b8` (light) / `#2bc0e0` (dark). Pressed: `#0b7f9c`.
- Light: bg `#f4f5f7`, surface `#ffffff`, text `#14161a`, muted `#6b7280`, line `#e7e9ee`, field `#f1f3f6`.
- Dark: bg `#0d0e11`, surface `#17191d`, text `#f2f4f7`, muted `#9aa1ac`, line `#2a2e35`, field `#121418`.
- Status colors: ok `#0f9d63`, warn `#b8741a`, danger `#d83a3a` (brighter variants in dark).
- Radius: cards/groups 16px, controls 11–12px, pills/switches 999px. Font: system stack; mono for IP/MAC/version values.
- Theme: follows OS (`prefers-color-scheme`) with a manual toggle persisted in `localStorage` (`gbw-theme`). Active tab persisted as `gbw-tab`.

## Files in this bundle
- `GrindByWeight.html` — the production single-file UI (bottom-bar navigation). This is what `GET /` should serve.
- `README.md` — this document.
