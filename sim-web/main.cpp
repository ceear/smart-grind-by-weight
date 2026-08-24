#include <lvgl.h>
#include <emscripten.h>
#include "config/constants.h"
#include "controllers/grind_mode.h"
#include "ui/screens/ready_screen.h"
#include "ui/screens/grinding_screen_arc.h"
#include "ui/screens/grinding_screen_chart.h"
// "screens/menu_screen.h" (not "ui/screens/menu_screen.h") matches the same
// include-spec production code uses (see src/ui/ui_manager.h) and, given
// this target's -I search order, is what lands on the shadow copy of
// menu_screen.h (whose sibling "../../bluetooth/manager.h" etc. resolve to
// the stand-in headers) instead of the real, unshadowed src/ui/screens/
// header (whose sibling includes pull in the real ESP32-only headers).
#include "screens/menu_screen.h"
// menu_screen.h only forward-declares WeightSensor (it needs it solely for
// pointer parameter types); main.cpp needs the full stub definition below to
// instantiate one. Resolves via the sim-web/shadow-stubs/ CMakeLists.txt -I
// entry, landing on the browser-safe stand-in rather than the real,
// ESP32-only HX711-backed src/hardware/WeightSensor.h.
#include "hardware/WeightSensor.h"
#include "ui/components/blocking_overlay.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {

constexpr int kDisplayWidth = 280;
constexpr int kDisplayHeight = 456;
constexpr float kTargetWeight = USER_SINGLE_ESPRESSO_WEIGHT_G;

ReadyScreen ready_screen;
GrindingScreenArc arc_screen;
GrindingScreenChart chart_screen;
MenuScreen menu_screen;
BluetoothManager stub_bluetooth;
GrindController stub_grind_controller;
DiagnosticsController stub_diagnostics;
WeightSensor stub_weight_sensor;
lv_obj_t* grind_button = nullptr;
lv_obj_t* grind_icon = nullptr;
lv_obj_t* layout_button = nullptr;
lv_obj_t* menu_exit_button = nullptr;
bool chart_layout = false;
bool grinding = false;
bool settling = false;
float weight_g = 0.0f;
float flow_gps = 0.0f;
uint32_t grind_started_ms = 0;
uint32_t last_update_ms = 0;

uint32_t now_ms() {
    return static_cast<uint32_t>(emscripten_get_now());
}

void set_grind_button(const char* symbol, uint32_t color) {
    if (grind_icon) lv_image_set_src(grind_icon, symbol);
    if (grind_button) lv_obj_set_style_bg_color(grind_button, lv_color_hex(color), 0);
}

void set_menu_visible(bool on); // defined below, used by grind_button_event

bool on_menu_tab() {
    return lv_tabview_get_tab_act(ready_screen.get_tabview()) == 3;
}

// Mirrors GrindingUIController::update_grind_button_icon()'s READY branches
// (src/ui/controllers/grinding_controller.cpp): on the 4th tab the big round
// button is a neutral-grey gear that opens the menu, everywhere else it's the
// red Play button that starts a grind.
void update_ready_button_icon() {
    if (on_menu_tab()) {
        set_grind_button(LV_SYMBOL_SETTINGS, THEME_COLOR_NEUTRAL);
    } else {
        set_grind_button(LV_SYMBOL_PLAY, THEME_COLOR_PRIMARY);
    }
}

void show_ready() {
    grinding = false;
    settling = false;
    arc_screen.hide();
    chart_screen.hide();
    ready_screen.show();
    update_ready_button_icon();
}

void show_active_grind_screen() {
    ready_screen.hide();
    if (chart_layout) {
        arc_screen.hide();
        chart_screen.show();
    } else {
        chart_screen.hide();
        arc_screen.show();
    }
}

void reset_grind_views() {
    arc_screen.update_profile_name("SINGLE");
    chart_screen.update_profile_name("SINGLE");
    arc_screen.update_target_weight(kTargetWeight);
    chart_screen.update_target_weight(kTargetWeight);
    arc_screen.update_current_weight(0.0f);
    chart_screen.update_current_weight(0.0f);
    arc_screen.update_progress(0);
    chart_screen.reset_chart_data();
}

void start_grind() {
    weight_g = 0.0f;
    flow_gps = 0.0f;
    grinding = true;
    settling = false;
    grind_started_ms = now_ms();
    last_update_ms = grind_started_ms;
    reset_grind_views();
    show_active_grind_screen();
    set_grind_button(LV_SYMBOL_STOP, THEME_COLOR_PRIMARY);
}

void grind_button_event(lv_event_t*) {
    if (ready_screen.is_visible()) {
        // Same branch the real GrindingUIController takes on a button press in
        // READY with current_tab == 3: open the menu instead of grinding.
        if (on_menu_tab()) {
            set_menu_visible(true);
            return;
        }
        start_grind();
    } else if (grinding || settling) {
        grinding = false;
        settling = false;
        set_grind_button(LV_SYMBOL_OK, THEME_COLOR_SUCCESS);
    } else {
        show_ready();
    }
}

void toggle_layout_event(lv_event_t*) {
    chart_layout = !chart_layout;
    if (!ready_screen.is_visible()) show_active_grind_screen();
}

// MenuScreen's own root object is transparent (LV_OPA_TRANSP) by design: on
// the real device UIManager::switch_to_state() hides ReadyScreen before
// showing it, so there is never anything behind it to see through to. This
// harness has to do that same hiding explicitly, or ReadyScreen's menu-tab
// placeholder ("MAIN/MENU") bleeds through the menu, and the sim-only
// Play/VIEW buttons (drawn straight onto lv_screen_active(), always on top)
// float over it.
//
// Hiding ReadyScreen also means its tabview can no longer receive the swipe
// that would take you back out - MenuScreen covers the full screen and
// consumes drags as its own list navigation, so a right-swipe inside the
// menu opens a submenu instead of leaving. Hence the sim-only EXIT button:
// on the real device the menu's own back-chevron leaves via the event
// bridge, which this simulator deliberately stubs out to a no-op.
void set_menu_visible(bool on) {
    if (on) {
        ready_screen.hide();
        menu_screen.show();
        lv_obj_add_flag(grind_button, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(layout_button, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(menu_exit_button, LV_OBJ_FLAG_HIDDEN);
    } else {
        menu_screen.hide();
        lv_obj_add_flag(menu_exit_button, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(grind_button, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(layout_button, LV_OBJ_FLAG_HIDDEN);
        ready_screen.show();
        update_ready_button_icon();
    }
}

// Reaching the 4th tab does NOT open the menu - on the device it shows
// ReadyScreen's own "MAIN MENU" page and turns the round button into a gear;
// only pressing that gear switches to UIState::MENU. Mirrored here so the
// simulator has the same two-step entry as the hardware.
void ready_tab_changed(lv_event_t*) {
    update_ready_button_icon();
}

void menu_exit_event(lv_event_t*) {
    // The device returns to READY with current_tab still 3, i.e. back onto the
    // gear page rather than a profile tab - stay on 3 here too. Swiping right
    // from there works normally again, since ReadyScreen is visible once more.
    set_menu_visible(false);
}

void create_grinder_controls() {
    grind_button = lv_button_create(lv_screen_active());
    lv_obj_set_size(grind_button, 100, 100);
    lv_obj_align(grind_button, LV_ALIGN_BOTTOM_MID, 0, -10);
    lv_obj_set_style_radius(grind_button, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(grind_button, lv_color_hex(THEME_COLOR_PRIMARY), 0);
    lv_obj_set_style_border_width(grind_button, 0, 0);
    lv_obj_set_style_shadow_width(grind_button, 0, 0);
    lv_obj_add_event_cb(grind_button, grind_button_event, LV_EVENT_CLICKED, nullptr);

    grind_icon = lv_image_create(grind_button);
    lv_image_set_src(grind_icon, LV_SYMBOL_PLAY);
    lv_obj_set_style_text_font(grind_icon, &lv_font_montserrat_24, 0);
    lv_obj_center(grind_icon);

    // Sim-only: switches Arc/Chart layout. Not part of the production UI -
    // the real device picks a layout via Settings, which is out of this
    // plan's scope (see "Not in scope" in the plan doc).
    layout_button = lv_button_create(lv_screen_active());
    lv_obj_set_size(layout_button, 70, 36);
    lv_obj_align(layout_button, LV_ALIGN_TOP_RIGHT, -6, 6);
    lv_obj_set_style_bg_color(layout_button, lv_color_hex(THEME_COLOR_ACCENT), 0);
    lv_obj_add_event_cb(layout_button, toggle_layout_event, LV_EVENT_CLICKED, nullptr);
    lv_obj_t* layout_label = lv_label_create(layout_button);
    lv_label_set_text(layout_label, "VIEW");
    lv_obj_center(layout_label);

    // Sim-only: leaves the menu. Needed because MenuScreen covers the screen
    // and eats the swipe that would otherwise take you back to the Ready
    // tabs - see set_menu_visible(). Hidden unless the menu is open.
    menu_exit_button = lv_button_create(lv_screen_active());
    lv_obj_set_size(menu_exit_button, 70, 36);
    lv_obj_align(menu_exit_button, LV_ALIGN_BOTTOM_RIGHT, -6, -6);
    lv_obj_set_style_bg_color(menu_exit_button, lv_color_hex(THEME_COLOR_ACCENT), 0);
    lv_obj_add_event_cb(menu_exit_button, menu_exit_event, LV_EVENT_CLICKED, nullptr);
    lv_obj_t* exit_label = lv_label_create(menu_exit_button);
    lv_label_set_text(exit_label, "EXIT");
    lv_obj_center(exit_label);
    lv_obj_add_flag(menu_exit_button, LV_OBJ_FLAG_HIDDEN);
}

void update_mock_grind() {
    if (!grinding && !settling) return;

    const uint32_t current_ms = now_ms();
    const float dt_s = std::min(0.1f, static_cast<float>(current_ms - last_update_ms) / 1000.0f);
    last_update_ms = current_ms;
    const float elapsed_s = static_cast<float>(current_ms - grind_started_ms) / 1000.0f;

    if (grinding) {
        flow_gps = std::min(1.75f, 0.25f + elapsed_s * 0.55f);
        weight_g += flow_gps * dt_s;
        if (weight_g >= kTargetWeight - 0.45f) {
            grinding = false;
            settling = true;
        }
    } else if (settling) {
        flow_gps *= std::pow(0.12f, dt_s);
        weight_g += flow_gps * dt_s;
        if (flow_gps < 0.015f) {
            settling = false;
            flow_gps = 0.0f;
            set_grind_button(LV_SYMBOL_OK, THEME_COLOR_SUCCESS);
        }
    }

    const int progress = std::clamp(static_cast<int>((weight_g / kTargetWeight) * 100.0f), 0, 100);
    arc_screen.update_current_weight(weight_g);
    chart_screen.update_current_weight(weight_g);
    arc_screen.update_progress(progress);
    chart_screen.add_chart_data_point(weight_g, flow_gps, current_ms);
}

void frame() {
    update_mock_grind();
    // update_diagnostics() throttles its Std Dev (g)/(ADC)/Noise level fields
    // internally to once per real second (a `static` last-update timestamp
    // inside menu_screen.cpp, compared against millis()) - that's the real
    // function's own designed usage pattern: cheap to call every frame,
    // self-throttled to do the actual work ~1x/sec. A single call at startup
    // (main()'s one-shot population) always lands inside that first second,
    // so those 3 fields never get set - only Status/Cal factor/Motor Latency
    // (not time-gated) show up. Calling it here every frame reaches the
    // gate for real once ~1s of wall-clock time has passed while the menu is
    // visible, matching how the real device's menu_controller.cpp drives it.
    // (update_diagnostics() itself no-ops instantly unless the menu is
    // visible, so this is cheap while the user is on the Ready/Grinding
    // screens too.)
    menu_screen.update_diagnostics(&stub_weight_sensor);
    lv_timer_handler();
}

} // namespace

int main() {
    lv_init();
    lv_tick_set_cb(now_ms);

    lv_display_t* display = lv_sdl_window_create(kDisplayWidth, kDisplayHeight);
    if (!display) {
        std::fprintf(stderr, "lv_sdl_window_create failed\n");
        return 1;
    }
    lv_sdl_window_set_title(display, "Smart Grind - Browser Simulator");
    lv_sdl_mouse_create();

    lv_obj_set_style_bg_color(lv_screen_active(), lv_color_hex(THEME_COLOR_BACKGROUND), 0);
    lv_obj_set_style_bg_opa(lv_screen_active(), LV_OPA_COVER, 0);

    // On the real device, UIManager::init() calls this once before creating
    // any screen (see src/ui/ui_manager.cpp). menu_screen.cpp's own page-change
    // handler calls refresh_statistics() (default show_overlay=true) every
    // time the Data or Stats page is opened, which reaches into this overlay
    // singleton - without init() here, its `label`/`overlay` members are still
    // null and LVGL's null-object assert fires, hanging the app the first time
    // either of those 2 of the 9 pages is visited. Not mentioned in the task
    // brief's Step 1, but required for the harness not to crash.
    BlockingOperationOverlay::getInstance().init();

    ready_screen.create();
    arc_screen.create();
    chart_screen.create();

    // hardware_manager is passed as nullptr deliberately: it's dereferenced
    // only by update_grind_mode_toggles() (hardware_manager->get_preferences()),
    // so that one call is skipped below rather than passing a fake non-null
    // pointer into a real dereference. Its 2 toggles just keep their
    // construction-time default off-state; every other page-populating
    // update_*/refresh_* call still runs so no page is left blank.
    menu_screen.create(&stub_bluetooth, &stub_grind_controller, /*grinding_screen=*/nullptr, /*hw_mgr=*/nullptr, &stub_diagnostics);
    // menu_screen.cpp guards update_info()/update_diagnostics()/refresh_statistics()
    // with `if (!visible) return;`, and MenuScreen::create() leaves `visible`
    // false. Calling them before show() (as a naive Step-1 transcription would)
    // is a silent no-op that leaves Info/Diagnostics permanently blank - so
    // show() runs first here to flip `visible` true (it's also, redundantly
    // but harmlessly, where the real show()->update_ble_status()/
    // update_brightness_sliders()/update_bluetooth_startup_toggle()/
    // update_logging_toggle()/update_grind_mode_toggles()/update_wifi_status()
    // chain runs). hide() right after keeps this invisible at startup like the
    // brief intends - nothing has been rendered yet, since the SDL/emscripten
    // main loop hasn't started.
    menu_screen.show();
    menu_screen.update_info(&stub_weight_sensor, /*uptime_ms=*/259200000UL, /*free_heap=*/168 * 1024);
    menu_screen.update_diagnostics(&stub_weight_sensor);
    menu_screen.update_ble_status();
    menu_screen.refresh_statistics(/*show_overlay=*/false);
    menu_screen.update_wifi_status();
    menu_screen.update_brightness_sliders();
    menu_screen.update_bluetooth_startup_toggle();
    menu_screen.update_logging_toggle();
    menu_screen.hide();

    // Controls first: ready_tab_changed() -> set_menu_visible() dereferences
    // grind_button/layout_button/menu_exit_button, so they must exist before
    // the handler that can touch them is ever registered.
    create_grinder_controls();
    lv_obj_add_event_cb(ready_screen.get_tabview(), ready_tab_changed, LV_EVENT_VALUE_CHANGED, nullptr);
    show_ready();

    emscripten_set_main_loop(frame, 0, 1);
    return 0;
}
