#include <lvgl.h>
#include <emscripten.h>
#include "config/constants.h"
#include "controllers/grind_mode.h"
#include "ui/screens/ready_screen.h"
#include "ui/screens/grinding_screen_arc.h"
#include "ui/screens/grinding_screen_chart.h"
#include "ui/screens/confirm_screen.h"
#include "ui/screens/calibration_screen.h"
// Shadowed like menu_screen.h (its own "../../controllers/autotune_controller.h"
// must land on the stand-in), so the bare spec resolves via ${SHADOW_ROOT}/ui.
#include "screens/autotune_screen.h"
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
// Bare spec, resolved via the ${SHADOW_ROOT}/ui include entry - the real,
// unmodified header (only its .cpp is stood in for). Needed to register the
// MENU_BACK handler that the menu's own back-chevron dispatches.
#include "event_bridge_lvgl.h"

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
ConfirmScreen confirm_screen;
CalibrationScreen calibration_screen;
AutoTuneScreen autotune_screen;
lv_obj_t* sim_notice = nullptr;
lv_obj_t* sim_notice_text = nullptr;
const char* pending_notice = nullptr;
void (*pending_confirm_action)() = nullptr;
BluetoothManager stub_bluetooth;
GrindController stub_grind_controller;
DiagnosticsController stub_diagnostics;
WeightSensor stub_weight_sensor;
lv_obj_t* grind_button = nullptr;
lv_obj_t* grind_icon = nullptr;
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

// GrindingUIController::handle_layout_toggle() on the device: tapping the arc
// or the chart itself swaps the two grinding layouts, and only while a grind
// is on screen (GRINDING / GRIND_COMPLETE / GRIND_TIMEOUT). The equivalent
// guard here is simply that neither screen is visible outside a grind.
void layout_toggle_event(lv_event_t*) {
    if (ready_screen.is_visible()) return;
    chart_layout = !chart_layout;
    show_active_grind_screen();
}

// MenuScreen's own root object is transparent (LV_OPA_TRANSP) by design: on
// the real device UIManager::switch_to_state() hides ReadyScreen before
// showing it, so there is never anything behind it to see through to. This
// harness has to do that same hiding explicitly, or ReadyScreen's menu-tab
// placeholder ("MAIN/MENU") bleeds through the menu and the round grind
// button (drawn straight onto lv_screen_active(), always on top) floats
// over it.
//
// Leaving the menu goes through the menu's own root back-chevron, not a
// sim-only button: menu_screen.cpp's back_event_handler fires
// EventType::MENU_BACK, and main() registers a handler for it below, the
// same way menu_controller.cpp does on the device.
void set_menu_visible(bool on) {
    if (on) {
        ready_screen.hide();
        menu_screen.show();
        lv_obj_add_flag(grind_button, LV_OBJ_FLAG_HIDDEN);
    } else {
        menu_screen.hide();
        lv_obj_clear_flag(grind_button, LV_OBJ_FLAG_HIDDEN);
        ready_screen.show();
        update_ready_button_icon();
    }
}

// The menu's hardware actions (Calibrate, Tune Pulses, Motor Test, Factory
// Reset, Purge Logs) all end somewhere this simulator cannot follow: they move
// the grinder motor or read the load cell. Rather than let them do nothing at
// all - which reads as a broken simulator - each one is followed to the last
// point that is still pure UI, and the boundary is then stated outright.
//
// This notice is the one piece of deliberately sim-only UI in the whole
// harness, so it is styled to be unmistakably not part of the device: an
// accent-bordered card with a "SIMULATOR" heading.
void show_sim_notice(const char* message) {
    menu_screen.hide();
    confirm_screen.hide();
    lv_label_set_text(sim_notice_text, message);
    lv_obj_clear_flag(sim_notice, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(sim_notice);
}

void sim_notice_ok_event(lv_event_t*) {
    lv_obj_add_flag(sim_notice, LV_OBJ_FLAG_HIDDEN);
    menu_screen.show();
}

// Shows the real ConfirmScreen with the device's own copy, taken verbatim from
// the matching MenuUIController::handle_* call. Cancel behaves exactly as on
// the device (back to the menu); confirming is where the simulator stops and
// says so.
// `notice` is what confirming leads to when the simulator has nothing further
// to show. Where it does - auto-tune has a real console and result screen -
// pass `action` instead and the dialog hands over to it.
void show_device_confirm(const char* title, const char* message, const char* confirm_text,
                         uint32_t confirm_color, const char* notice, void (*action)() = nullptr) {
    pending_notice = notice;
    pending_confirm_action = action;
    menu_screen.hide();
    confirm_screen.show(title, message, confirm_text, lv_color_hex(confirm_color));
}

void confirm_ok_event(lv_event_t*) {
    confirm_screen.hide();
    if (pending_confirm_action) {
        pending_confirm_action();
    } else {
        show_sim_notice(pending_notice);
    }
}

void confirm_cancel_event(lv_event_t*) {
    confirm_screen.hide();
    menu_screen.show();
}

// --- Calibration: a walkthrough of the real screen's four steps -------------
// set_step() drives all of the screen's own labels and button states, so the
// harness only has to advance the step and feed the readings the load cell
// would supply. On the device the OK button unlocks when a stable weight (or
// a finished noise measurement) arrives; there is no load cell here, so it is
// re-enabled directly - that is the one thing faked, and it is what makes the
// steps walkable at all.
void calibration_apply_step(CalibrationStep step) {
    calibration_screen.set_step(step);
    switch (step) {
        case CAL_STEP_EMPTY:
            calibration_screen.update_current_weight(0.0f);
            break;
        case CAL_STEP_WEIGHT:
            calibration_screen.update_current_weight(100.2f);
            calibration_screen.update_calibration_weight(100.0f);
            calibration_screen.set_ok_button_enabled(true);
            break;
        case CAL_STEP_NOISE_CHECK:
            calibration_screen.update_noise_status("Status: OK", lv_color_hex(THEME_COLOR_SUCCESS));
            calibration_screen.update_noise_metric(0.02f);
            calibration_screen.set_ok_button_enabled(true);
            break;
        case CAL_STEP_COMPLETE:
            break;
    }
}

void calibration_open() {
    menu_screen.hide();
    calibration_screen.show();
    calibration_apply_step(CAL_STEP_EMPTY);
}

void calibration_close() {
    calibration_screen.hide();
    menu_screen.show();
}

void calibration_ok_event(lv_event_t*) {
    switch (calibration_screen.get_step()) {
        case CAL_STEP_EMPTY:       calibration_apply_step(CAL_STEP_WEIGHT); break;
        case CAL_STEP_WEIGHT:      calibration_apply_step(CAL_STEP_NOISE_CHECK); break;
        case CAL_STEP_NOISE_CHECK: calibration_apply_step(CAL_STEP_COMPLETE); break;
        case CAL_STEP_COMPLETE:
            calibration_screen.hide();
            show_sim_notice("Nothing was calibrated.\n\n"
                            "This walkthrough shows the real screens and steps, "
                            "but there is no load cell behind them - the weights "
                            "you saw are fixed demo values.");
            break;
    }
}

void calibration_cancel_event(lv_event_t*) {
    calibration_close();
}

// --- Auto-tune: the real console, replayed from a canned transcript ---------
// The device streams these lines from AutoTuneController as it pulses the
// motor. Nothing is measured here, so a fixed transcript is written into the
// same real console widget and followed by the real result screen.
lv_timer_t* autotune_timer = nullptr;

// The run "finishing" after a beat, so the console is actually readable before
// the result replaces it. On the device this transition happens when the
// controller reports COMPLETE_SUCCESS.
void autotune_finish_cb(lv_timer_t*) {
    autotune_timer = nullptr; // repeat_count 1 - LVGL deletes it after this call
    autotune_screen.show_success_screen(62.0f, 68.0f);
}

void autotune_open() {
    menu_screen.hide();
    confirm_screen.hide();
    autotune_screen.show();
    autotune_screen.show_console_screen();
    autotune_screen.append_console_message("Priming chute...");
    autotune_screen.append_console_message("Binary search: 90ms -> miss");
    autotune_screen.append_console_message("Binary search: 70ms -> hit");
    autotune_screen.append_console_message("Binary search: 60ms -> miss");
    autotune_screen.append_console_message("Verification 3/3 ok");
    autotune_timer = lv_timer_create(autotune_finish_cb, 2500, nullptr);
    lv_timer_set_repeat_count(autotune_timer, 1);
}

void autotune_close_event(lv_event_t*) {
    if (autotune_timer) {
        lv_timer_delete(autotune_timer);
        autotune_timer = nullptr;
    }
    autotune_screen.hide();
    show_sim_notice("Nothing was tuned.\n\n"
                    "The console is a fixed transcript and the result a fixed "
                    "number - auto-tune needs the real motor and load cell to "
                    "measure anything.");
}

// Reaching the 4th tab does NOT open the menu - on the device it shows
// ReadyScreen's own "MAIN MENU" page and turns the round button into a gear;
// only pressing that gear switches to UIState::MENU. Mirrored here so the
// simulator has the same two-step entry as the hardware.
void ready_tab_changed(lv_event_t*) {
    update_ready_button_icon();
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

    // Tap-to-swap-layout, wired the same way GrindingUIController::
    // setup_event_handlers() does it on the device: a CLICKED handler on each
    // grinding screen's own root object, not a separate button.
    lv_obj_add_event_cb(arc_screen.get_screen(), layout_toggle_event, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(chart_screen.get_screen(), layout_toggle_event, LV_EVENT_CLICKED, nullptr);
}

void create_sim_notice() {
    sim_notice = lv_obj_create(lv_screen_active());
    lv_obj_set_size(sim_notice, LV_PCT(88), LV_SIZE_CONTENT);
    lv_obj_center(sim_notice);
    lv_obj_set_style_bg_color(sim_notice, lv_color_hex(THEME_COLOR_BACKGROUND), 0);
    lv_obj_set_style_bg_opa(sim_notice, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(sim_notice, lv_color_hex(THEME_COLOR_ACCENT), 0);
    lv_obj_set_style_border_width(sim_notice, 2, 0);
    lv_obj_set_style_radius(sim_notice, 8, 0);
    lv_obj_set_style_pad_all(sim_notice, 14, 0);
    lv_obj_set_layout(sim_notice, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(sim_notice, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(sim_notice, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(sim_notice, 10, 0);
    lv_obj_clear_flag(sim_notice, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* heading = lv_label_create(sim_notice);
    lv_label_set_text(heading, "SIMULATOR");
    lv_obj_set_style_text_color(heading, lv_color_hex(THEME_COLOR_ACCENT), 0);

    sim_notice_text = lv_label_create(sim_notice);
    lv_obj_set_width(sim_notice_text, LV_PCT(100));
    lv_label_set_long_mode(sim_notice_text, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(sim_notice_text, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(sim_notice_text, lv_color_hex(THEME_COLOR_TEXT_PRIMARY), 0);

    lv_obj_t* ok = lv_button_create(sim_notice);
    lv_obj_set_style_bg_color(ok, lv_color_hex(THEME_COLOR_ACCENT), 0);
    lv_obj_add_event_cb(ok, sim_notice_ok_event, LV_EVENT_CLICKED, nullptr);
    lv_obj_t* ok_label = lv_label_create(ok);
    lv_label_set_text(ok_label, "BACK TO MENU");
    lv_obj_center(ok_label);

    lv_obj_add_flag(sim_notice, LV_OBJ_FLAG_HIDDEN);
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

    confirm_screen.create();
    confirm_screen.hide();
    lv_obj_add_event_cb(confirm_screen.get_confirm_button(), confirm_ok_event, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(confirm_screen.get_cancel_button(), confirm_cancel_event, LV_EVENT_CLICKED, nullptr);

    calibration_screen.create();
    calibration_screen.hide();
    lv_obj_add_event_cb(calibration_screen.get_ok_button(), calibration_ok_event, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(calibration_screen.get_cancel_button(), calibration_cancel_event, LV_EVENT_CLICKED, nullptr);

    autotune_screen.create();
    autotune_screen.hide();
    lv_obj_add_event_cb(autotune_screen.get_ok_button(), autotune_close_event, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(autotune_screen.get_cancel_button(), autotune_close_event, LV_EVENT_CLICKED, nullptr);

    create_sim_notice();

    // Registered exactly as menu_controller.cpp registers its own, so the
    // menu's real rows and buttons drive these. Dialog titles, wording, button
    // captions and colours below are copied verbatim from the matching
    // MenuUIController::handle_* call - what you read here is what the device
    // shows.
    using ET = EventBridgeLVGL::EventType;

    // The menu's root back-chevron. This one is fully real: it leaves the menu
    // just as handle_back() does on the device.
    EventBridgeLVGL::register_handler(ET::MENU_BACK, [](lv_event_t*) { set_menu_visible(false); });

    // handle_calibrate() switches straight to UIState::CALIBRATION - no dialog
    // on the device, so this opens the real screen directly too.
    EventBridgeLVGL::register_handler(ET::MENU_CALIBRATE, [](lv_event_t*) { calibration_open(); });

    EventBridgeLVGL::register_handler(ET::MENU_AUTOTUNE, [](lv_event_t*) {
        show_device_confirm("Auto-Tune Setup",
                            "Before starting:\n\n"
                            "- Beans loaded\n"
                            "- Cup on scale\n\n"
                            "Process takes ~1 min.",
                            "START", THEME_COLOR_ACCENT,
                            /*notice=*/nullptr, autotune_open);
    });

    EventBridgeLVGL::register_handler(ET::MENU_MOTOR_TEST, [](lv_event_t*) {
        show_device_confirm("MOTOR TEST",
                            "Motor will be engaged for 1 second."
                            "\n\n"
                            "Make sure grinder is safe to run.",
                            "RUN", THEME_COLOR_SUCCESS,
                            "The motor test is not part of this simulator.\n\n"
                            "It drives the real grinder motor.");
    });

    EventBridgeLVGL::register_handler(ET::MENU_RESET, [](lv_event_t*) {
        show_device_confirm("FACTORY RESET",
                            "This will reset all settings to factory defaults:\n\n"
                            "\xE2\x80\xA2 Profile weights\n"
                            "\xE2\x80\xA2 Calibration data\n"
                            "\xE2\x80\xA2 Grind history\n"
                            "\xE2\x80\xA2 Lifetime statistics\n\n"
                            "This action cannot be undone.",
                            "RESET", THEME_COLOR_ERROR,
                            "Factory reset is not part of this simulator.\n\n"
                            "There is no NVS storage or grind history behind "
                            "these pages - every value you see is static demo "
                            "data.");
    });

    EventBridgeLVGL::register_handler(ET::MENU_PURGE, [](lv_event_t*) {
        show_device_confirm("PURGE LOGS",
                            "This will remove all saved grind log files from flash.\n"
                            "Lifetime statistics will be preserved."
                            "\n\n"
                            "This action cannot be undone.",
                            "PURGE LOGS", THEME_COLOR_ERROR,
                            "Purging logs is not part of this simulator.\n\n"
                            "There is no flash storage behind these pages - the "
                            "session and event counts are static demo data.");
    });

    // Controls first: ready_tab_changed() -> update_ready_button_icon()
    // touches grind_button, so it must exist before the handler that can
    // reach it is ever registered.
    create_grinder_controls();
    lv_obj_add_event_cb(ready_screen.get_tabview(), ready_tab_changed, LV_EVENT_VALUE_CHANGED, nullptr);
    show_ready();

    emscripten_set_main_loop(frame, 0, 1);
    return 0;
}
