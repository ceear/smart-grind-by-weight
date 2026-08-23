## Project Overview

ESP32-S3 intelligent coffee scale with grind-by-weight functionality. Features predictive grinding system, LVGL touch UI, and BLE OTA updates. Automatically grinds coffee beans to precise target weights using flow prediction and pulse correction algorithms.

## Essential Commands

All development tasks use the unified cross-platform Python tool:

```bash
# Build and upload
python3 tools/grinder.py build-upload

# Data analysis (exports data and launches Streamlit report)  
python3 tools/grinder.py analyze
```

**Common Commands:**
- `python3 tools/grinder.py build` - Build firmware only
- `python3 tools/grinder.py upload` - Upload latest firmware via BLE
- `python3 tools/grinder.py export` - Export grind data to database
- `python3 tools/grinder.py report` - Launch Streamlit report from existing data
- `python3 tools/grinder.py scan` - Scan for BLE devices
- `python3 tools/grinder.py info` - Get device system information
- `python3 tools/grinder.py clean` - Clean build artifacts

## Architecture Rules (binding — read before changing tasks, memory, or dependencies)

Full text with rationale, review checklist and known deviations: **`docs/ARCHITECTURE_RULES.md`**.

These are constraints, not preferences. The grind loop runs at 20 ms; a stall longer than one cycle makes the stop decision late, and a late stop is an overdose. If a change cannot satisfy a rule, redesign the change — do not relax the rule.

**Priority hierarchy: grinding always wins, then the display, then everything else.**

```
Core 0 — real-time, exclusive          Core 1 — everything else
  WeightSampling  P4  20ms               Bluetooth  P3  20ms  (*)
  GrindControl    P3  20ms               UIRender   P2  16ms
                                         FileIO     P1 100ms
  Nothing else may run here.             Network    P1  10ms
```
(*) Known deviation: BLE currently outranks the UI — see `docs/ARCHITECTURE_RULES.md` §7.

* **Core 0 is reserved.** No new task on Core 0, and never create a task unpinned (`tskNO_AFFINITY`/core `-1`) — the scheduler may place it there.
* **New feature tasks run at priority 1 on Core 1.** Priority 3 and 4 belong to the grind path.
* **Pin third-party library tasks explicitly** in `platformio.ini` before merging the library. Library defaults are often hostile (AsyncTCP defaults to priority 10, unpinned). Check with `grep -rn "xTaskCreate" .pio/libdeps/*/<lib>/src/`.
* **Blocking calls** (`delay()`, filesystem I/O, flash writes, TLS, `portMAX_DELAY`) only inside a priority ≤ 1 Core 1 task — never in an unpinned library callback, never inside `portENTER_CRITICAL`, never on the UI task beyond one 16 ms frame.
* **Never call into another task's subsystem directly.** Use the generation-counter poll (`SettingsService::generation_` → `UIManager::update()`) or a command queue. Direct calls into GrindController/Grinder/WeightSensor from network, BLE or UI callbacks are forbidden; lock-free read-only getters are fine.
* **No flash/NVS writes during an active grind** — they suspend the instruction cache on both cores. Skip writes when the value is unchanged.
* **Memory:** static/stack over heap; no `String` concatenation in loops (use `snprintf` into sized buffers); large static assets served from flash via `send_P()`, never copied into a `String`; no JSON library; LVGL stays in PSRAM.
* **Dependencies:** no external library without written justification — the Arduino core already provides `WebServer`, `DNSServer`, `WiFi`, `ESPmDNS`, `Preferences`. Flash budget ceiling is 85 % of the 3.145.728 B app partition (currently ~74 %).
* **Minimal architectural change.** Integrate into the existing layers and reuse existing coordination primitives. All settings go through the `SettingsService` registry — never write settings directly to NVS.
* **Keep the network layer read-mostly.** No write path into grind control without an explicit product decision; its absence is a deliberate design property.

## Architecture

**4-Layer Architecture:**
1. **Hardware Layer** (`src/hardware/`): ESP32-S3 peripheral abstraction
2. **Control Layer** (`src/controllers/`): Business logic and algorithms  
3. **System Layer** (`src/system/`): State management
4. **UI Layer** (`src/ui/`): LVGL touchscreen interface
5. **Network Layer** (`src/network/`): WiFi + web interface (see `docs/WIFI_WEB.md`)

**Key Components:**
- **HardwareManager**: Central hardware coordinator
- **GrindController**: 9-phase state machine with predictive flow control, 10 pulse corrections, mechanical instability detection, and time mode additional pulses
- **LoadCell (HX711)**: Multi-mode precision weight measurement (instant, smoothed, filtered), calibration flag, noise diagnostics
- **DiagnosticsController**: System health monitoring (calibration status, sustained noise, mechanical instability), state persistence, hysteresis, priority-based warnings
- **UIManager**: 7 screens with LVGL integration; menu page surfaces quick Tools (Scale view, Calibrate, Tune Pulses, Motor Test) followed by Settings (Bluetooth, WiFi, Display, Grind Settings) and Info sections (Diagnostics, System Info, Logs & Data, Lifetime Stats), warning icon indicator, split-button layout for time mode pulses
- **StateMachine**: Central state coordination (READY → GRINDING → GRIND_COMPLETE)
- **SettingsService** (`src/system/`): Single source of truth for all user settings (NVS registry + validated getters/setters + JSON). Shared by the device menu and the web interface so both produce identical results; UI applies cross-task changes via a generation poll in `UIManager::apply_runtime_settings()`.
- **WiFiManager** (`src/network/`): Non-blocking WiFi lifecycle (OFF / CLIENT / SETUP_AP), event-driven connect, backoff reconnect, async scan, mDNS, NVS credentials. Never blocks boot or the real-time path; runs concurrently with BLE via software coexistence.
- **WebServerManager** (`src/network/`): Synchronous web server (Arduino-core, no external deps) serving an embedded gzip UI from flash, the REST API, a captive portal, and full-image OTA via `esp_ota_ops`. Serviced by a dedicated low-priority **Network task** on Core 1.

**Update Intervals:** 20ms grind control, 25ms load cell (active), 50ms UI/hardware

**Grind Phases:**
- Standard phases: IDLE, INITIALIZING, SETUP, TARING, TARE_CONFIRM, PRIME, PRIME_SETTLING, PREDICTIVE, PULSE_DECISION, PULSE_EXECUTE, PULSE_SETTLING, FINAL_SETTLING, TIME_GRINDING, COMPLETED, TIMEOUT
- `TIME_ADDITIONAL_PULSE` - Dedicated phase for post-completion additional grinding pulses in time mode
- `PURGE_CONFIRM` - Pauses after chute operation (in Purge mode) to allow user to discard grinds before continuing to main grind
- **Timeout**: 30-second maximum from grind start (includes taring), auto-stops and requires user acknowledgment

**Grinder Purge/Prime:**
- **Always runs** before weight-mode grinding to saturate the grinder for accurate latency detection
- **Prime mode**: Keeps coffee, continues immediately to PREDICTIVE phase
- **Purge mode** (default): Shows confirmation popup, waits for user to discard stale grinds, then continues
- **Configurable amount**: 0.1g-5.0g (default 1.0g), replaces old hardcoded `GRIND_PRIME_TARGET_WEIGHT_G`
- **Purge popup**: "Keep purge grinds from now on" checkbox switches mode from Purge → Prime in preferences
- **Logging disabled** during PURGE_CONFIRM phase to avoid capturing data while paused
- **Preferences**: `chute_mode` (int: 0=Prime, 1=Purge, default=1), `chute_amount_g` (float: 0.1-5.0, default=1.0)

**Time Mode Pulses:** Split-button completion screen (OK + PULSE), `TIME_ADDITIONAL_PULSE` phase, 100ms duration

**Grind Settings:** Configurable through Menu → Grind Settings page
- **Mode Selection**: Radio buttons for Weight/Time mode selection
- **Swipe Gestures Toggle**: Enable/disable vertical swipe gestures for mode switching (default: disabled)
- **Automation**: Start on Cup and Return on Removal toggles
- **Purging**: Radio buttons (Prime/Purge) and Amount slider (0.1g-5.0g)
- **Preferences**: `swipe.enabled` (boolean), `grind_mode` (0=Weight, 1=Time), `chute_mode` (0=Prime, 1=Purge), `chute_amount_g` (float)
- **Behavior**: Swipe gestures only work when enabled; direct mode selection always works

**Color Scheme (RGB565):**
- `COLOR_PRIMARY`: 0xFF0000 (Red) - Primary theme color
- `COLOR_ACCENT`: 0x00AAFF (Blue) - Highlights and accents
- `COLOR_SUCCESS`: 0x00AA00 (Green) - Success states
- `COLOR_WARNING`: 0xCC8800 (Orange) - Warning states
- `COLOR_BACKGROUND`: 0x000000 (Black) - Background
- `COLOR_TEXT_PRIMARY`: 0xFFFFFF (White) - Primary text

**Font Usage Hierarchy:**
- `lv_font_montserrat_24`: Standard text and button labels
- `lv_font_montserrat_32`: Button symbols (OK, CLOSE, PLUS, MINUS)
- `lv_font_montserrat_36`: Screen titles
- `lv_font_montserrat_56`: Large weight displays

## Development Notes

* When modifying this codebase, follow the existing architectural patterns, maintain the clean separation between layers, and ensure any timing-critical code respects the established update intervals.
* use macos compatible commands. macos uses python3
* after making a test build let me know the build number
* Always read entire files. Otherwise, you don’t know what you don’t know, and will end up making mistakes, duplicating code that already exists, or misunderstanding the architecture.  
* Commit early and often. When working on large tasks, your task could be broken down into multiple logical milestones. After a certain milestone is completed and confirmed to be ok by the user, you should commit it. If you do not, if something goes wrong in further steps, we would need to end up throwing away all the code, which is expensive and time consuming.  
* Your internal knowledgebase of libraries might not be up to date. When working with any external library, unless you are 100% sure that the library has a super stable interface, you will look up the latest syntax and usage via either Perplexity (first preference) or web search (less preferred, only use if Perplexity is not available)  
* Do not say things like: “x library isn’t working so I will skip it”. Generally, it isn’t working because you are using the incorrect syntax or patterns. This applies doubly when the user has explicitly asked you to use a specific library, if the user wanted to use another library they wouldn’t have asked you to use a specific one in the first place.  
* Always run linting after making major changes. Otherwise, you won’t know if you’ve corrupted a file or made syntax errors, or are using the wrong methods, or using methods in the wrong way.   
* Please organise code into separate files wherever appropriate, and follow general coding best practices about variable naming, modularity, function complexity, file sizes, commenting, etc.  
* Code is read more often than it is written, make sure your code is always optimised for readability  
* Unless explicitly asked otherwise, the user never wants you to do a “dummy” implementation of any given task. Never do an implementation where you tell the user: “This is how it *would* look like”. Just implement the thing.  
* Whenever you are starting a new task, it is of utmost importance that you have clarity about the task. You should ask the user follow up questions if you do not, rather than making incorrect assumptions.  
* Do not carry out large refactors unless explicitly instructed to do so.  
* When starting on a new task, you should first understand the current architecture, identify the files you will need to modify, and come up with a Plan. In the Plan, you will think through architectural aspects related to the changes you will be making, consider edge cases, and identify the best approach for the given task. Get your Plan approved by the user before writing a single line of code.   
* If you are running into repeated issues with a given task, figure out the root cause instead of throwing random things at the wall and seeing what sticks, or throwing in the towel by saying “I’ll just use another library / do a dummy implementation”.   
* You are an incredibly talented and experienced polyglot with decades of experience in diverse areas such as software architecture, system design, development, UI & UX, copywriting, and more.  
* When doing UI & UX work, make sure your designs are both aesthetically pleasing, easy to use, and follow UI / UX best practices. You pay attention to interaction patterns, micro-interactions, and are proactive about creating smooth, engaging user interfaces that delight users.   
* When you receive a task that is very large in scope or too vague, you will first try to break it down into smaller subtasks. If that feels difficult or still leaves you with too many open questions, push back to the user and ask them to consider breaking down the task for you, or guide them through that process. This is important because the larger the task, the more likely it is that things go wrong, wasting time and energy for everyone involved.
- Touch polling now uses the IDF I2C master driver with ACK checking disabled so idle NACKs don't spam logs. Toggle `DEBUG_SUPPRESS_TOUCH_I2C_ERRORS` to 0 if you need the raw driver output for troubleshooting.
- Use the src/config/constants.h aggregation file to include constants / settings - dont refer to config files directly.
- When new features have been added and tested always update the docs as well
- when making a commit, only focus on the end result not the process we went through to get to the end result
