#include <lvgl.h>
#include <emscripten.h>
#include "config/constants.h"
#include "controllers/grind_mode.h"
#include "ui/screens/ready_screen.h"
#include "ui/screens/grinding_screen_arc.h"
#include "ui/screens/grinding_screen_chart.h"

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

void show_ready() {
    grinding = false;
    settling = false;
    arc_screen.hide();
    chart_screen.hide();
    ready_screen.show();
    set_grind_button(LV_SYMBOL_PLAY, THEME_COLOR_PRIMARY);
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
    lv_obj_t* layout_btn = lv_button_create(lv_screen_active());
    lv_obj_set_size(layout_btn, 70, 36);
    lv_obj_align(layout_btn, LV_ALIGN_TOP_RIGHT, -6, 6);
    lv_obj_set_style_bg_color(layout_btn, lv_color_hex(THEME_COLOR_ACCENT), 0);
    lv_obj_add_event_cb(layout_btn, toggle_layout_event, LV_EVENT_CLICKED, nullptr);
    lv_obj_t* layout_label = lv_label_create(layout_btn);
    lv_label_set_text(layout_label, "VIEW");
    lv_obj_center(layout_label);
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

    ready_screen.create();
    arc_screen.create();
    chart_screen.create();
    create_grinder_controls();
    show_ready();

    emscripten_set_main_loop(frame, 0, 1);
    return 0;
}
