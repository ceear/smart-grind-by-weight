// Stand-in for src/ui/event_bridge_lvgl.cpp. The real header (copied
// unmodified into the shadow tree) is authoritative for EventType and the
// class shape; only the .cpp is replaced, because the real one #includes
// ui_manager.h, which pulls in every screen and controller in the project.
//
// handle_event()/register_handler() below are the real .cpp's implementation
// verbatim, minus its LOG_BLE warning for unhandled types: the dispatch table
// is just a std::array of std::function indexed by EventType, with no
// UIManager involvement at all. Keeping it real means the simulator can use
// the genuine event path where it needs to - main.cpp registers MENU_BACK so
// the menu's own back-chevron leaves the menu, exactly as menu_controller.cpp
// does on the device - instead of bolting a sim-only button onto the UI.
//
// dispatch_event() stays a no-op: it is the only member that genuinely needs
// UIManager, and nothing this simulator compiles routes through it.
#include "event_bridge_lvgl.h"

class UIManager; // never defined, never instantiated - ui_manager stays null
UIManager* EventBridgeLVGL::ui_manager = nullptr;
std::array<EventBridgeLVGL::EventHandler, static_cast<size_t>(EventBridgeLVGL::EventType::COUNT)>
    EventBridgeLVGL::custom_handlers{};

void EventBridgeLVGL::dispatch_event(lv_event_t*) {
    // Real code checks `if (!ui_manager) return;` first - always true here.
}

void EventBridgeLVGL::handle_event(EventBridgeLVGL::EventType event_type, lv_event_t* e) {
    size_t index = static_cast<size_t>(event_type);
    if (index < custom_handlers.size()) {
        auto& handler = custom_handlers[index];
        if (handler) {
            handler(e);
            return;
        }
    }
    // Unregistered types fall through silently. On the device that's a logged
    // warning; here it is the normal case for every event except MENU_BACK,
    // since this simulator deliberately wires up no controllers.
}

void EventBridgeLVGL::register_handler(EventBridgeLVGL::EventType event_type, EventHandler handler) {
    custom_handlers[static_cast<size_t>(event_type)] = std::move(handler);
}
