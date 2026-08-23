# Architecture Rules

**Binding engineering rules for this firmware. These are not style preferences — they are the constraints that keep grinding accurate.**

Every change, feature, refactor, or dependency addition must satisfy these rules. If a change cannot satisfy them, that is a signal to redesign the change, not to relax the rule. Deviations require an explicit, documented decision (see §8).

> **Why this document exists.** A comparison against a downstream fork (see `WIFI_FORK_COMPARISON_HANDOUT.md`) showed how a well-intentioned, competently written feature can still break real-time behaviour — not through sloppy code, but through an untuned library default that placed HTTP handlers *above* the grind-control task. The fork's author had even written down the right rule; it just was not enforceable anywhere. This document is the enforceable version.

---

## 1. The priority hierarchy

**Grinding always wins. Then the display. Then everything else.**

```
Core 0 — real-time, exclusive          Core 1 — everything else
┌──────────────────────────────┐       ┌──────────────────────────────┐
│ WeightSampling      P4  20ms │       │ Bluetooth   P3  20ms   (*)   │
│ GrindControl        P3  20ms │       │ UIRender    P2  16ms         │
└──────────────────────────────┘       │ FileIO      P1 100ms         │
                                        │ Network     P1  10ms         │
   Nothing else may run here.           └──────────────────────────────┘
```

Defined in `src/config/system.h:42-47` and `src/config/network.h:44-47`. Pinning happens in `src/tasks/task_manager.cpp`.

### R1 — Core 0 is reserved for the real-time path
Only `WeightSampling` and `GrindControl` may be pinned to Core 0. No new task may be pinned there, and **no task may be created unpinned** (`tskNO_AFFINITY` / core `-1`), because the scheduler may then place it on Core 0.

### R2 — No new task may exceed priority 2
Any new feature task runs at **priority 1** on **Core 1** unless there is a written justification. Priority 3 and 4 belong to the grind path. A feature that "needs" a high priority is a feature that is doing too much work in the wrong place.

### R3 — Library task parameters must be pinned explicitly
If a third-party library creates its own task, its core, priority and stack **must** be pinned via build flags in `platformio.ini` before the library is merged. Library defaults are frequently hostile — the canonical example is AsyncTCP, whose defaults are priority 10 with no core affinity.

Verify for any new library:
```bash
grep -rn "xTaskCreate" .pio/libdeps/*/<library>/src/
```

### R4 — A blocking call is only acceptable inside its own low-priority task
`delay()`, filesystem I/O, flash writes, TLS handshakes and `portMAX_DELAY` waits are permitted **only** on a Core 1 task at priority ≤ 1. They are never permitted:
- in a callback owned by a library task whose priority you have not pinned,
- inside `portENTER_CRITICAL`,
- on the UI task, if they can exceed one frame interval (16 ms).

### R5 — Never call into a subsystem from a foreign task
Cross-task communication uses one of the two established patterns:

1. **Generation counter poll** — the writer persists state and bumps an atomic counter; the owning task notices and applies it in its own context. Reference implementation: `SettingsService::generation_` (`src/system/settings_service.cpp:103`) polled in `UIManager::update()` (`src/ui/ui_manager.cpp:128-132`).
2. **Command queue** — the producer validates and enqueues; the owning task dequeues and executes.

Direct calls into `GrindController`, `Grinder` or `WeightSensor` from a network, BLE or UI callback are forbidden. Read-only access to lock-free getters (`is_active()`, `get_instant_weight()`) is acceptable.

### R6 — No flash writes during an active grind
NVS writes suspend the instruction cache on **both** cores. Guard every write path with a grind-active check, and skip the write entirely when the value is unchanged (`settings_service.cpp:98`, `:111`, `:123`).

---

## 2. Memory management

### R7 — Prefer static and stack allocation over the heap
Long-lived buffers are fixed-size members or file-scope arrays. Request-scoped buffers are stack arrays with a named size constant. The heap is a last resort, and every heap allocation on a repeatable path is a defect waiting to fragment internal RAM.

Reference: `WiFiManager::cached_ip_` is `char[16]`, deliberately not a `String`, to avoid a cross-task realloc race (`src/network/wifi_manager.h:76-81`).

### R8 — Never build a response by string concatenation in a loop
Use `snprintf` into a sized buffer, or stream in chunks. Repeated `String +=` fragments internal RAM.

*Known violations to fix opportunistically:* `src/network/web_server.cpp:152-171` (scan response) and `:192-198` (WiFi confirmation page).

### R9 — Static assets are served from flash, never copied to the heap
Web assets are gzipped into PROGMEM at build time (`tools/build-scripts/gen_web_assets.py` → `src/network/web_assets.h`) and served with `send_P()`. A response API that takes ownership of the content — copying it into a `String` — must not be used for large assets.

### R10 — No JSON library
Serialisation is hand-rolled `snprintf` into sized buffers; parsing is targeted key extraction. ArduinoJson and equivalents pull in dynamic allocation for no benefit at this payload size.

### R11 — LVGL stays in PSRAM
Internal DRAM is reserved for BLE, WiFi and FreeRTOS task stacks. Do not move LVGL's pool back to internal RAM (`include/lv_conf.h:45-47`).

---

## 3. Dependencies and architectural change

### R12 — No external library without a written justification
The Arduino core already provides `WebServer`, `DNSServer`, `WiFi`, `ESPmDNS` and `Preferences`. A new dependency must state, in the PR or commit message, what it provides that the core cannot, and what its task/heap footprint is. Every dependency is flash budget, version-compatibility risk, and a task you now have to pin (R3).

### R13 — Respect the flash budget
The app partition is 3.145.728 B. Current usage is ~74 %. Treat **85 % as a hard ceiling** — three app slots plus delta OTA need the headroom. Report the size delta of any feature that adds more than ~20 KB.

### R14 — Minimal architectural change
New features integrate into the existing layer structure (Hardware / Control / System / UI / Network) and reuse the existing coordination primitives. Do not introduce a parallel settings path, a second state machine, or a new cross-task mechanism when `SettingsService` or an existing queue already covers it. Large refactors require explicit approval.

### R15 — Settings have exactly one source of truth
All user-facing settings live in the `SettingsService` registry (`src/system/settings_service.cpp:14-41`). Device menu and web interface must go through the same typed setters so the two surfaces cannot drift. Never write a setting directly to NVS from a feature module.

### R16 — Keep the network layer read-mostly
The network layer may read firmware state for status reporting. It must not gain a write path into grind control (start/stop/tare/calibration) without an explicit product decision — that write path is the single largest source of coupling and real-time risk, and its absence is a deliberate design property.

---

## 4. Review checklist

Run through this before merging anything that touches tasks, memory, or dependencies:

- [ ] No new task on Core 0, and no unpinned task
- [ ] New task priority ≤ 2, on Core 1
- [ ] Any new library's internal task parameters pinned in `platformio.ini`
- [ ] No blocking call outside a priority ≤ 1 Core 1 task
- [ ] No direct calls into GrindController / Grinder / WeightSensor from a foreign task
- [ ] No flash/NVS write reachable while a grind is active
- [ ] No `String` concatenation in a loop; response buffers are sized and `snprintf`-filled
- [ ] Large static assets served from flash, not copied
- [ ] New settings registered in `SettingsService`, not written directly
- [ ] Flash usage still below 85 % — size delta reported
- [ ] `docs/` updated if behaviour changed

---

## 5. Verification commands

```bash
# All task creations with their core/priority arguments
grep -rn -A9 "xTaskCreatePinnedToCore\|xTaskCreate(" src/ | grep -i "priority\|core\|stack\|\""
```

```bash
# Any library that creates its own task
grep -rn "xTaskCreate" .pio/libdeps/*/*/src/ 2>/dev/null
```

```bash
# Blocking calls outside the network task
grep -rn "delay(\|portMAX_DELAY\|portENTER_CRITICAL" src/ --include=*.cpp
```

```bash
# Current flash usage
python3 tools/grinder.py build 2>&1 | grep -E "^(RAM|Flash):"
```

---

## 6. Rationale in one paragraph

The grind control loop runs at 20 ms. A stall longer than one cycle means the stop decision arrives late, and a late stop on a grind-by-weight scale is an overdose — the exact failure the product exists to prevent. Every rule above traces back to that number. Priority and core rules keep anything from preempting the loop; memory rules keep internal RAM from fragmenting to the point where the radio stack or a task stack fails to allocate; dependency rules keep both of the above verifiable rather than inherited from a library's defaults.

---

## 7. Known deviations

Documented honestly so they are not mistaken for compliance.

| Deviation | Location | Status |
|---|---|---|
| **Bluetooth (P3) outranks UIRender (P2)** on Core 1, contradicting "grinding, then display, then the rest". `BluetoothManager::enable()`/`disable()` contain blocking `delay()` calls, so BLE state changes can visibly stall the display. | `src/config/system.h:44`, `:46`; `src/bluetooth/manager.cpp:127-135`, `:305-309` | Pre-existing. Not changed unilaterally — changing BLE priority affects OTA throughput and needs a deliberate decision. |
| **WiFi driver calls from the UI task** — `wifi_manager.enable()/disable()`, `start_setup_ap()`, `clear_credentials()` are invoked directly from the LVGL render task. `WiFi.mode()`/`softAP()` can take hundreds of ms. | `src/ui/controllers/menu_controller.cpp:308-315`, `:331`, `:338` | Violates R5. Fix: deferred request flag consumed by the network task in `handle()`. |
| **Network task not in `are_tasks_healthy()`** and not registered with `esp_task_wdt`. | `src/tasks/task_manager.cpp:594-601` | The missing WDT registration is partly intentional — the web OTA upload runs on this task. The missing health check is not. |
| **`String` concatenation in loops** in two web handlers. | `src/network/web_server.cpp:152-171`, `:192-198` | Violates R8. Low severity, fix opportunistically. |

---

## 8. Changing these rules

These rules describe hard-won properties of the system, not preferences. To change one:

1. State which rule and why the current constraint is wrong or obsolete.
2. State what replaces it and how the 20 ms guarantee is still met.
3. Record the decision here, in §7 if it is a deviation or in the rule text if it is a genuine revision.

Silently violating a rule and documenting it afterwards is not the same as changing it.
