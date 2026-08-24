// Stand-in for src/ui/event_bridge_lvgl.cpp. The real header (copied
// unmodified into the shadow tree) is authoritative for EventType and the
// class shape; only the .cpp is replaced, because the real one #includes
// ui_manager.h, which pulls in every screen and controller in the project.
// This reproduces the real .cpp's actual behavior for this plan's use:
// nothing calls register_handler(), so every dispatch already falls
// through to a no-op there too - this file doesn't change what happens,
// only what it takes to compile.
#include "event_bridge_lvgl.h"

class UIManager; // never defined, never instantiated - ui_manager stays null
UIManager* EventBridgeLVGL::ui_manager = nullptr;

void EventBridgeLVGL::dispatch_event(lv_event_t*) {
    // Real code checks `if (!ui_manager) return;` first - always true here.
}

void EventBridgeLVGL::handle_event(EventBridgeLVGL::EventType, lv_event_t*) {
    // Real code looks up a registered std::function handler and no-ops if
    // none is registered - always true here, since register_handler() is
    // never called anywhere in this plan.
}

void EventBridgeLVGL::register_handler(EventBridgeLVGL::EventType, EventHandler) {
    // Intentionally empty - no controller ever calls this in this plan.
}
