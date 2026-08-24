# Browser LVGL simulator

Runs the real Ready screen and both Grinding screen layouts (Arc, Chart) —
the actual production `src/ui/screens/*.cpp` files, unmodified, compiled to
WebAssembly — in any modern browser. No Windows, no Visual Studio, no ESP32
board required.

`sim-web/spike/` is the Task 1 feasibility probe, kept for reference only -
build this parent directory (`sim-web/`), not `sim-web/spike/`.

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
  animations exactly as they render on-device. Moving *through* the menu is
  real — drilling into a page, the back-chevron, and the confirmation
  dialogs behind Motor Test, Tune Pulses, Factory Reset and Purge Logs are
  all the genuine screens with the device's own wording — but **nothing you
  change has any effect**: toggles, sliders and radio buttons animate and
  then do nothing, because no control path sits behind them.

  Where a menu entry would start something physical (calibration, the motor,
  wiping flash), the simulator follows it as far as it is still pure UI —
  through the confirmation dialog, and through the Calibration and Auto-Tune
  screens themselves — and then says outright that this is the boundary, in
  a clearly-marked SIMULATOR notice. That notice is the one piece of
  deliberately non-device UI in the whole harness — it exists so a dead end
  reads as "left out on purpose" rather than "broken".

The Edit dialog, OTA, and the PurgeConfirm popup are not included — they're
reached through a navigation layer this simulator doesn't build, and
`menu_screen.cpp` never references any of them directly (confirmed by grep,
not assumed).

`ConfirmScreen`, `CalibrationScreen` and `AutoTuneScreen` *are* included, as
part of the same visual-only tier as the menu: they are the screens the
menu's Tools entries lead to, they are pure LVGL, and leaving them out made
those entries look broken. Calibration walks all four of its real steps and
auto-tune plays its real console and result screen — on fixed demo readings,
since there is no load cell or motor here.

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

These are the device's own controls, not simulator inventions - the harness
wires them the same way the real controllers do.

- Click the round button: start a grind (Ready screen) / stop a grind (while
  grinding) / acknowledge a finished grind.
- Tap the arc or the chart itself while a grind is on screen: switches
  between the two grinding layouts.
- Swipe/drag left on the Ready screen (click-drag with a mouse) to reach the
  4th tab, "MAIN MENU". The round button turns into a grey gear there -
  press it to open the real Settings/Menu screens (see Scope above:
  visual-only, no working interactions).
- Inside the menu, the back-chevron at the top left goes up one level, and
  pressing it on the root page leaves the menu and returns to the gear page.

## If the menu build breaks after editing menu_screen.cpp

The Settings/Menu screen is compiled from the **real, unmodified**
`src/ui/screens/menu_screen.cpp`/`.h` - copied fresh into `sim-web/build/shadow-src/`
on every build (see `sim-web/CMakeLists.txt`, `shadow_menu_tree`). It never
silently goes stale. What it *can* do is fail to **compile**, if
`menu_screen.cpp`/`.h` starts calling a method this simulator doesn't know
about yet - one you just added, or one that was already there but this
simulator's stub layer never needed until now.

### Symptom

`cmake --build build` fails with something like:

```
error: 'class BluetoothManager' has no member named 'get_signal_strength'
```

or

```
undefined reference to `StatisticsManager::get_grinds_today() const'
```

### Diagnosis

The error names the exact class and method. That class is one of the
hand-written stand-ins in `sim-web/shadow-stubs/` - each file's own header
comment names the real header it replaces and why (see also
`docs/superpowers/plans/2026-08-23-browser-lvgl-simulator.md`'s "Menu
stub surface" table for the full original audit). The stand-in doesn't have the
method your change added.

### Fix

1. Open the matching file in `sim-web/shadow-stubs/` (e.g.
   `sim-web/shadow-stubs/bluetooth/manager.h` for a `BluetoothManager`
   error).
2. Add the missing method with a plausible static return value, in the
   same one-line style as its neighbors:
   ```cpp
   float get_signal_strength() const { return -55.0f; }
   ```
3. Rebuild: `cmake --build build`.

If the new method's return type is itself a project type this simulator
doesn't have a stand-in for yet, add a minimal stand-in for that type too,
in the matching `sim-web/shadow-stubs/<subsystem>/` location - copy the
pattern of the existing stand-ins (a small class with only the methods
actually called, each returning a fixed value; no logic).

### If a *new* real subsystem header gets `#include`d by menu_screen.h

If `menu_screen.h`/`.cpp` starts `#include`ing a project header this
simulator hasn't seen before (not just a new method on an existing one),
the build error will instead be a "file not found" for that header, or
errors from inside a real ESP32 header (`<WiFi.h>`, `<BLEDevice.h>`, etc.)
that got pulled in unshadowed.

This needs **two** additions, not one - a same-named file under
`sim-web/shadow-stubs/` alone is **not** enough, because of exactly the
quirk that motivated the shadow-tree design in the first place: a quoted
`"../../X"` include (which is how `menu_screen.h`/`.cpp` reaches every
sibling subsystem header) resolves against its *own* directory first,
and the `-I` fallback search that follows concatenates the *entire*
relative spec onto each `-I` directory rather than matching by basename -
so a one-level `shadow-stubs/` directory can never satisfy a two-level
`"../../X"` include no matter what's inside it (verified empirically
during Task 5). The reliable fix mirrors the hand-written stub into the
generated shadow tree itself, at the exact depth where `menu_screen.h`'s
own first-try resolution finds it directly - the same mechanism already
used for every other stand-in it reaches this way.

1. Add the new stand-in header at `sim-web/shadow-stubs/<subsystem>/<file>.h`
   (copy the pattern of the existing stand-ins - a small class with only
   the methods actually called, each returning a fixed value, no logic).
2. In `sim-web/CMakeLists.txt`, add `<subsystem>/<file>.h` to the
   `SHADOW_STUB_MIRROR_FILES` list, and add `"${SHADOW_ROOT}/<subsystem>"`
   to the `make_directory` command's argument list if `<subsystem>` is a
   directory not already listed there. **This list only controls what the
   custom command declares as its `OUTPUT`/`DEPENDS` - it does not, by
   itself, copy anything.**
3. In that same `add_custom_command` block, add one more line next to the
   other `COMMAND ${CMAKE_COMMAND} -E copy ...` lines:
   ```cmake
   COMMAND ${CMAKE_COMMAND} -E copy "${SHADOW_STUBS_DIR}/<subsystem>/<file>.h" "${SHADOW_ROOT}/<subsystem>/<file>.h"
   ```
   The nine existing entries are hand-written, one `COMMAND` line per file
   - not generated from the `SHADOW_STUB_MIRROR_FILES` list by a loop.
   Skipping this step is the single most likely way to get this wrong:
   step 2 alone still "compiles" as valid CMake and the build will even
   run, but the new header is never physically copied, so `menu_screen.h`
   still can't find it at its first-try resolved path - the build fails
   at the same "file not found" error you started from, even though the
   list edit looked like enough.
4. Rebuild: `cmake --build build`. The new file is now copied into the
   shadow tree on every build alongside `menu_screen.cpp`/`.h`, so it
   never manually drifts either.

(A stand-in reached only from `sim-web/main.cpp` or another harness file -
not from inside `menu_screen.h`/`.cpp` itself - doesn't need this second
step: `main.cpp` isn't inside the shadow tree, so its own bare
`#include "<subsystem>/<file>.h"` already falls through cleanly to the
plain `shadow-stubs` entry in `target_include_directories`. The two-step
mirroring is specifically for headers `menu_screen.h`/`.cpp` reaches via
its own `"../../X"` relative includes.)

### If you'd rather not maintain the stand-in

`MenuScreen::create()` builds every page unconditionally inside the real,
unmodified `menu_screen.cpp` - there's no per-page toggle on the harness
side to delete, so you can't drop a single page without editing that real
file, which this whole design exists to avoid. Two honest options instead:

1. Write the missing stand-in method anyway, with any fixed return value
   (see "Fix" above) - usually a few minutes of work, and the default
   choice.
2. Leave it unwritten and accept that one page renders with default/blank
   values until you get to it - the rest of the menu keeps working either
   way, since each page's `update_*`/`refresh_*` call is independent.
