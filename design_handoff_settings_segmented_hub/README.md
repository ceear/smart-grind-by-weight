# Handoff: Settings-Menü Redesign — „Segmented Hub" (Design C)

## Overview
Dieses Paket beschreibt das Redesign **ausschließlich des Settings-Menüs** der Grind-by-Weight (GBW) Kaffeemühle. Ziel: das heutige, lange vertikale Scroll-Menü aus full-width Button-Kacheln durch einen **schlankeren, moderneren „Segmented Hub"** zu ersetzen — mit einem Segment-Control (Tools / Settings / System), kurzen Listen ohne globalen Scroll und **Inline-Controls** (Toggle/Slider direkt in der Zeile, ohne Sub-Page).

**Scope-Grenze (wichtig):** Nur das Menü-Shell (`menu_screen.cpp` / `.h`, der Aufbau in `MenuScreen::create()` und die `create_menu_item` / `create_separator` Liste). Die **Sub-Pages bleiben funktional unverändert** (Bluetooth, WiFi, Display, Grind Settings, Scale, Diagnostics, Info, Logs & Data, Lifetime Stats). Andere Screens (Grinding, Calibration, OTA, Edit, …) werden **nicht** angefasst.

**Zielhardware:** Waveshare ESP32-S3-Touch-AMOLED-1.64″ — **280 × 456 px**, AMOLED Hochformat, kapazitiver Touch (FT3168), Display-Controller CO5300. ESP32-S3 + LVGL.

---

## About the Design Files
Die Dateien in diesem Bundle (`Settings Menu Redesign.html`, `styles.css`, `app.js`) sind **Design-Referenzen, erstellt in HTML/CSS/JS** — ein Prototyp, der **Aussehen und Verhalten** zeigt. Das ist **kein** Produktionscode zum 1:1-Kopieren.

**Deine Aufgabe:** Das Design C aus dem Prototyp in der **bestehenden LVGL-C++-Firmware** nachbauen — mit deren etablierten Mustern (`lv_obj_*`, die Helfer in `ui/ui_helpers.cpp`, die Theme-Konstanten aus `config/constants.h`, die Montserrat-Fonts). Der HTML-Prototyp dient als visuelle/verhaltensbezogene Spezifikation, nicht als Quelle zum Transpilieren.

Im Prototyp sind **alle drei** Vorschläge (A/B/C) enthalten, damit Kontext sichtbar bleibt — **umzusetzen ist nur Variante C („Segmented Hub")**, das mittlere/rechte Gerät mit dem Segment-Control oben.

## Fidelity
**High-fidelity.** Layout, Abstände, Zeilenhöhen, Icon-Größen und Interaktionen sind final gedacht. Recreate pixel-nah mit den vorhandenen Firmware-Mitteln.

⚠️ **Eine Annahme:** Die **exakten Theme-Hex-Werte** liegen in `config/constants.h`, das dem Designer **nicht** vorlag. Der Prototyp nutzt AMOLED-plausible Platzhalter. **Verwende verbindlich die echten `THEME_COLOR_*`-Konstanten der Firmware** (siehe „Design Tokens"), nicht die Hex-Werte aus `styles.css`.

---

## Target screen: „Settings" (Segmented Hub)

### Layout (280 × 456, von oben nach unten)
1. **App-Bar** — Höhe ~52 px. Links Back-Chevron (`LV_SYMBOL_LEFT` bzw. das bestehende `back_chevron`-Muster aus `MenuScreen::create()`), Titel „Settings" zentriert (Montserrat 36, `THEME_COLOR_TEXT_SECONDARY`). Hintergrund `THEME_COLOR_BACKGROUND` (AMOLED-Schwarz).
2. **Segment-Control** — direkt unter der App-Bar. Container `THEME_COLOR_NEUTRAL`, `THEME_CORNER_RADIUS_PX`, ~6 px Innen-Padding, 3 gleich breite Segmente: **Tools · Settings · System**. Aktives Segment: Hintergrund heller (siehe Tokens), Text `THEME_COLOR_TEXT_PRIMARY`; inaktiv Text `THEME_COLOR_TEXT_SECONDARY`. Montserrat 24.
3. **Listen-Bereich** — zeigt **nur die Items des aktiven Tabs** (≤ 4 Zeilen → praktisch kein Scrollen). Scrollbar `LV_SCROLLBAR_MODE_OFF` (passt ohne Scroll); nur falls ein Tab überläuft, `MODE_AUTO`.

### Zeilen-Typen (statt fetter Kacheln)
Jede Zeile: **min-height 56 px**, horizontaler Flex, 14 px gap, Padding 10/16. Aufbau: `[Icon 22px] [Body: Label + optionale Sub-Zeile] [Trailing-Control]`. Press-State: Hintergrund kurz auf eine subtile Surface-Farbe. **Inset-Haarlinie** als Trenner (1 px, `THEME_COLOR_TEXT_SECONDARY` @ ~8 % Opazität, links 50 px eingerückt) — **keine** dreiteiligen Separator-Balken mehr.

Trailing-Control je Item-Typ:
- **nav** → Chevron rechts (`THEME_COLOR_SECONDARY`), öffnet die bestehende Sub-Page via `lv_menu_set_load_page_event(...)`.
- **toggle** → `lv_switch` inline (z. B. Bluetooth, WiFi). Toggle schaltet **direkt** den Zustand, **ohne** Sub-Page. Aktiv = `THEME_COLOR_SUCCESS`.
- **slider** → `lv_slider` inline in einer zweiten Zeile innerhalb der Row (z. B. Display-Helligkeit), rechts ein Wert-Label `THEME_COLOR_PRIMARY`.

### Tab-Inhalte (mappt 1:1 auf die heutige `create_menu_item`-Liste)
**Tools:** Scale (nav → `scale_page`) · Calibrate (nav, Event `MENU_CALIBRATE`) · Tune Pulses (nav, Event `MENU_AUTOTUNE`) · Motor Test (nav, Event `MENU_MOTOR_TEST`).
**Settings:** Bluetooth (inline toggle) · WiFi (inline toggle) · Display (inline slider → Helligkeit) · Grind Settings (nav → `grind_mode_page`).
**System:** Diagnostics (nav → `diagnostics_page`, Status-Dot) · System Info (nav → `info_page`) · Logs & Data (nav → `data_page`) · Lifetime Stats (nav → `stats_page`).

> Die Inline-Controls in **Settings** sind eine Effizienz-Verbesserung: Bluetooth/WiFi/Helligkeit brauchen für die Kern-Aktion keine eigene Sub-Page mehr. Die **vollständigen** Sub-Pages (BLE-Startup-Toggle, BLE-Status/Timer, WiFi SSID/IP/Setup, Screensaver-Helligkeit) bleiben über die `nav`-Variante bzw. ein „⋯/Details"-Antippen erreichbar — **keine Funktion entfällt**.

### Icons
Der Prototyp nutzt SVG-Line-Icons. In LVGL: entweder vorhandene `LV_SYMBOL_*` (Settings/BT/WiFi/…) verwenden **oder** eine kleine Montserrat-Icon-/eigene Symbol-Font ergänzen. Icons sind **optional** für die Funktion, aber zentral für die Scanbarkeit — bitte einplanen.

---

## Interactions & Behavior
- **Segment-Wechsel:** Tippen auf ein Segment tauscht **nur die sichtbare Item-Liste** (show/hide bzw. Liste neu befüllen) und setzt `scroll_top = 0`. **Kein** `lv_menu`-Page-Reload, kein Neu-Erzeugen von Objekten beim Wechsel.
- **nav-Zeile:** lädt die bestehende Sub-Page (gleiche `lv_menu_set_load_page_event`-Verkabelung wie heute). Back-Chevron kehrt zur Hub-Ansicht zurück.
- **inline toggle:** `LV_EVENT_VALUE_CHANGED` → bestehende Handler (z. B. BLE enable/disable, WiFi enable) direkt aufrufen; Tap auf den Switch darf **nicht** die Zeile/Navigation triggern (Event-Bubbling stoppen).
- **inline slider:** `LV_EVENT_VALUE_CHANGED` → Helligkeit live setzen + Wert-Label aktualisieren (bestehende `update_brightness_*`-Logik wiederverwenden).
- **Press-Feedback:** kurze Hintergrund-Aufhellung der Zeile.

## State Management
Keine neuen Persistenz-Felder nötig. Wiederverwendung der bestehenden Zustände/Handler aus `MenuScreen` / `MenuUIController`:
- aktiver Tab-Index (0..2) als einfaches Member im `MenuScreen`.
- Toggle-/Slider-Werte stammen weiter aus den vorhandenen Quellen (BluetoothManager, Preferences/Brightness). Inline-Controls sind nur eine **neue Darstellung** derselben Zustände — bei Tab-/Menü-Anzeige mit den bestehenden `update_*`-Funktionen synchronisieren.

---

## ⚡ Scroll- & Handling-Optimierungen (verbindlich umzusetzen)
Die 8 Hinweise sind code-fundiert aus `menu_screen.cpp` / `menu_controller.cpp` / `ui_helpers.cpp` abgeleitet. Sie gelten zusätzlich zum Redesign.

1. **Lazy Sub-Pages.** Heute erzeugt `MenuScreen::create()` **alle 9** Sub-Pages beim Boot (`create_info_page`, `create_bluetooth_page`, … `create_diagnostics_page`). Inhalte erst beim **ersten Öffnen** der jeweiligen Page bauen → schnellerer Boot, weniger RAM, weniger Layout-/Invalidation-Last beim Scrollen.

2. **Nur sichtbare Page aktualisieren.** `MenuUIController::update()` ist bereits auf ~4 Hz gedrosselt (`last_status_update_ms_`, 250 ms), ruft dann aber **alle vier** Updater gleichzeitig (`update_info` + `update_diagnostics` + `update_ble_status` + `update_wifi_status`), obwohl nur eine Page sichtbar ist. Auf die **aktuell sichtbare** Page/den aktiven Tab gaten (vgl. `lv_menu_get_cur_main_page()` bzw. neuer Tab-Index) → weniger CPU/NVS pro Tick, glatteres Scrollen.

3. **Leichtere Zeilen.** Jede heutige Kachel via `create_menu_item` ≈ Container + Flex-Row + Label(s) + 10 px Margin. Die neue 56-px-Zeile mit **einem** Label + Icon + Haarlinie hat weniger Objekte → geringere Layout-Kosten pro Frame. Vermeide unnötige verschachtelte Container.

4. **Separatoren vereinfachen.** Heute baut `create_separator()` **3 Objekte** (linke Linie + Label + rechte Linie, `THEME_COLOR_TEXT_SECONDARY`). Ersetzen durch **ein** Overline-Label (bzw. im Segment-Modell entfallen Separatoren ganz) → 2 Objekte weniger pro Sektion.

5. **Momentum & Snap.** Für scrollende Listen `LV_OBJ_FLAG_SCROLL_MOMENTUM` + `LV_OBJ_FLAG_SCROLL_ELASTIC` setzen (iOS-Gefühl). Falls eine Tab-Liste doch überläuft: `lv_obj_set_scroll_snap_y(list, LV_SCROLL_SNAP_NONE)` bewusst wählen; Snap nur, wenn es sich gut anfühlt.

6. **Kein Page-Reload beim Tab-Wechsel.** Den Hub **nicht** über `lv_menu`-Navigation realisieren. Stattdessen Segment-Control = `lv_btnmatrix` **oder** ein eigener 3-Button-Row + drei Listen-Container, von denen jeweils nur einer sichtbar ist (show/hide). Das vermeidet teures Neu-Erzeugen der Page bei jedem Wechsel (Hauptquelle von Hängern).

7. **AMOLED-Strom.** Große, dauerhaft gefüllte `THEME_COLOR_NEUTRAL`-Flächen leuchten permanent. Schwarzer Hintergrund (`THEME_COLOR_BACKGROUND`) + Haarlinien + sparsamer Akzent senkt Verbrauch und wirkt moderner. Zeilen bevorzugt transparent auf Schwarz, nur Press-State/aktives Segment eingefärbt.

8. **Inline-Controls statt Sub-Page.** BLE/WiFi/Helligkeit als Inline-Toggle/Slider sparen je einen Page-Wechsel → flachere Bedienung, weniger Touch-Events, weniger Re-Layouts. Schwergewichtige Pages (Diagnostics, Stats, Info) bleiben `nav`.

---

## Design Tokens (VERBINDLICH — echte Firmware-Konstanten)
Alle aus `config/constants.h` (`lv_color_hex(THEME_COLOR_*)`). **Echte Werte der Firmware verwenden**, nicht die Prototyp-Hex.

| Token | Verwendung im Redesign |
|---|---|
| `THEME_COLOR_BACKGROUND` | Screen-/Listen-Hintergrund (AMOLED-Schwarz) |
| `THEME_COLOR_NEUTRAL` | Segment-Container, Press-/Surface-Flächen |
| `THEME_COLOR_PRIMARY` | Akzent, aktive Slider-Werte, TARE-Button |
| `THEME_COLOR_ACCENT` | sekundärer Akzent (z. B. Slider-Indicator) |
| `THEME_COLOR_SECONDARY` | Chevrons, Titel-Label |
| `THEME_COLOR_TEXT_PRIMARY` | primärer Zeilen-Text, aktives Segment |
| `THEME_COLOR_TEXT_SECONDARY` | Sub-Text, Overlines, Haarlinien (mit Opazität), inaktives Segment |
| `THEME_COLOR_SUCCESS` | aktive Toggles, „OK"-Status-Dot |
| `THEME_COLOR_WARNING` | Warn-Status, Screensaver-Slider |
| `THEME_COLOR_ERROR` | Factory Reset / Fehlerzustände |
| `THEME_CORNER_RADIUS_PX` | Eckenradius Segment/Surfaces |

**Fonts** (vorhanden, vgl. `ui_manager.h`):
- `lv_font_montserrat_24` — Zeilen-Text, Segment-Labels, Sub-Text
- `lv_font_montserrat_28` — Button-Default (`style_as_button`)
- `lv_font_montserrat_32` — Symbole (Back-Chevron etc.)
- `lv_font_montserrat_36` — Screen-Titel „Settings"
- `lv_font_montserrat_56` / `_60` — große Wert-Anzeigen (Scale-Page, unverändert)

**Maße:** App-Bar ~52 px · Zeile min 56 px · Icon 22 px · Switch ~46×28 px · Touch-Ziel ≥ 44 px (Pflicht).

---

## Files in diesem Bundle
- `Settings Menu Redesign.html` — Prototyp aller 3 Vorschläge (A/B/C). **Relevant: Variante C**, das Gerät mit Segment-Control oben.
- `styles.css` — Styles/Tokens des Prototyps (Hex = Platzhalter, siehe oben).
- `app.js` — Daten-Modell + Aufbau-Logik. Für C relevant: `buildC()` (Segment-Control, `render(idx)`, Inline-Toggle/-Slider) sowie das gemeinsame Slide-in-Detail (`detailShell`, `wireDevice`).

## Relevante Firmware-Dateien (im `ui/`-Ordner des Projekts)
- `ui/screens/menu_screen.cpp` / `menu_screen.h` — **Haupt-Umbau hier** (`MenuScreen::create()`, `create_menu_item`, `create_separator`, alle `create_*_page`).
- `ui/controllers/menu_controller.cpp` — `MenuUIController::update()` (Optimierung #2), Toggle-/WiFi-Handler.
- `ui/ui_helpers.cpp` / `.h` — `style_as_button`, `create_button`, Slider-/Toggle-Helfer.
- `config/constants.h` — **alle Theme-Tokens** (Quelle der echten Hex-Werte).

## Was NICHT geändert werden darf
- Inhalt/Funktion der Sub-Pages (nur Erreichbarkeit ggf. via Inline-Control verkürzt).
- Andere Screens (Grinding, Calibration, OTA, Edit, Ready, Confirm, …).
- Event-Verträge (`EventBridgeLVGL::EventType::MENU_*`) — weiter verwenden.
