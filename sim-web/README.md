# Browser LVGL simulator

Runs the real Ready screen and both Grinding screen layouts (Arc, Chart) —
the actual production `src/ui/screens/*.cpp` files, unmodified, compiled to
WebAssembly — in any modern browser. No Windows, no Visual Studio, no ESP32
board required.

## Scope

This is **not** a full-device simulator, but it covers more than the fork's
Windows-only `sim/` does. Two tiers of coverage, on purpose:

- **Ready screen + both Grinding layouts (Arc, Chart) — real and
  interactive.** Real, unmodified `src/ui/screens/*.cpp`. The Play/Stop
  button and the rising-weight animation are a **fake, deterministic
  curve** written for this harness — not the real `GrindController`
  algorithm.
- **Settings/Menu (all 9 pages) — real and visual-only.** Real, unmodified
  `src/ui/screens/menu_screen.cpp`/`.h`, compiled via a shadow source tree
  (see "If the menu build breaks" below) and populated once with static
  demo data. You can see every page, its real layout, and its real LVGL
  animations exactly as they render on-device. **No menu interaction is
  simulated** — nothing here is wired to a working control path, so
  buttons, toggles, and navigation don't do anything real. This exists to
  answer "what does the menu look like and how is it animated," not "does
  the menu work."

Calibration, Autotune, the Confirm/Edit dialogs, OTA, and the
PurgeConfirm popup are not included — they're reached through a navigation
layer this simulator doesn't build, and `menu_screen.cpp` never references
any of them directly (confirmed by grep, not assumed).

## Setup (one-time)

Install the Emscripten SDK: https://emscripten.org/docs/getting_started/downloads.html

```bash
git clone https://github.com/emscripten-core/emsdk.git
cd emsdk
./emsdk install latest
./emsdk activate latest
source ./emsdk_env.sh
```

## Build

```bash
cd sim-web
emcmake cmake -B build
cmake --build build
```

## Run

```bash
cd sim-web/build
python3 -m http.server 8080
```

Open http://localhost:8080/smart-grind-web-sim.html

## Controls

- Click the round button: start a grind (Ready screen) / stop a grind (while grinding).
- Click "VIEW" (top right): switch between the Arc and Chart grinding layouts.
