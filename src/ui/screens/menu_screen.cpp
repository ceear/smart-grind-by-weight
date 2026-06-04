#include "menu_screen.h"
#include <Arduino.h>
#include <algorithm>
#include "../../config/constants.h"
#include "../../logging/grind_logging.h"
#include "../../system/statistics_manager.h"
#include "../../hardware/hardware_manager.h"
#include "../../network/wifi_manager.h"
#include "../../system/settings_service.h"
#include "../icons/gbw_icons.h"
#include "grinding_screen.h"
#include "../event_bridge_lvgl.h"
#include "../../config/logging.h"
#include "../components/blocking_overlay.h"

static void back_event_handler(lv_event_t * e)
{
    lv_obj_t * obj = lv_event_get_target_obj(e);
    lv_obj_t * menu = (lv_obj_t *)lv_event_get_user_data(e);

    if(lv_menu_back_button_is_root(menu, obj)) {
        // Call the EventBridge handle_event directly with MENU_BACK event
        EventBridgeLVGL::handle_event(EventBridgeLVGL::EventType::MENU_BACK, e);
    }
}

void MenuScreen::create(BluetoothManager* bluetooth, GrindController* grind_ctrl, GrindingScreen* grind_screen, class HardwareManager* hw_mgr, DiagnosticsController* diag_ctrl) {
    bluetooth_manager = bluetooth;
    grind_controller = grind_ctrl;
    grinding_screen = grind_screen;
    hardware_manager = hw_mgr;
    diagnostics_controller = diag_ctrl;

    screen = lv_obj_create(lv_scr_act());
    lv_obj_set_size(screen, LV_PCT(100), LV_PCT(100));
    lv_obj_align(screen, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(screen, 0, 0);
    lv_obj_set_style_pad_all(screen, 0, 0);

    visible = false;
    scale_active = false;
    active_tab_ = 0;
    segment_ = nullptr;
    list_tools_ = list_settings_ = list_system_ = nullptr;
    hub_ble_sw_ = hub_wifi_sw_ = hub_ble_sub_ = hub_wifi_sub_ = nullptr;
    hub_bright_slider_ = hub_bright_val_ = hub_diag_dot_ = nullptr;
    scale_page = nullptr;
    scale_weight_label = nullptr;
    scale_tare_button = nullptr;
    scale_item = nullptr;
    grinder_purge_mode_radio_group = nullptr;
    grinder_purge_amount_slider = nullptr;
    grinder_purge_amount_label = nullptr;
    grind_freshness_hours_slider = nullptr;
    grind_freshness_hours_label = nullptr;
    lv_obj_add_flag(screen, LV_OBJ_FLAG_HIDDEN);

    // Create menu UI immediately at boot for instant access
    create_menu_ui();
}

void MenuScreen::create_menu_ui() {
    if (menu) {
        return; // Already created
    }

    LOG_BLE("[%lums MENU] Creating menu UI\n", millis());

    // Create menu instead of tabview
    menu = lv_menu_create(screen);
    lv_obj_set_size(menu, LV_PCT(100), LV_PCT(100));
    lv_obj_align(menu, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_set_style_bg_opa(menu, LV_OPA_TRANSP, 0);
    lv_obj_set_style_pad_all(menu, 0, 0);
    lv_menu_set_mode_root_back_button(menu, LV_MENU_ROOT_BACK_BUTTON_ENABLED);
    lv_obj_add_event_cb(menu, back_event_handler, LV_EVENT_CLICKED, menu);

    // Get header and set up flex layout
    lv_obj_t* header = lv_menu_get_main_header(menu);
    lv_obj_set_layout(header, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(header, LV_FLEX_FLOW_ROW);
    // Pack left: back-chevron, then the title immediately after it. A trailing
    // spacer reserves room for the status icons on the right.
    lv_obj_set_flex_align(header, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_coord_t title_base_height = lv_font_get_line_height(&lv_font_montserrat_36);
    lv_coord_t title_target_height = (title_base_height * 3) / 2; // ~50% taller
    lv_coord_t title_padding = (title_target_height - title_base_height) / 2;
    lv_obj_set_style_min_height(header, title_target_height, 0);
    lv_obj_set_style_pad_top(header, title_padding, 0);
    lv_obj_set_style_pad_bottom(header, title_padding, 0);

    // Get the header label
    lv_obj_t* header_label = lv_obj_get_child(header, -1);
    if (header_label) {
        lv_obj_set_style_text_align(header_label, LV_TEXT_ALIGN_LEFT, 0);
        lv_obj_set_style_text_font(header_label, &lv_font_montserrat_32, 0);
        lv_obj_set_style_text_color(header_label, lv_color_hex(THEME_COLOR_TEXT_SECONDARY), 0);
        lv_obj_set_style_min_height(header_label, title_target_height, 0);
        lv_obj_set_style_pad_top(header_label, title_padding, 0);
        lv_obj_set_style_pad_bottom(header_label, title_padding, 0);
        // Fill the space between the back-chevron and the right-hand spacer.
        // Single line; titles too wide to fit scroll back and forth (marquee)
        // instead of being clipped, so they stay fully readable and never run
        // under the status icons.
        lv_obj_set_flex_grow(header_label, 1);
        lv_label_set_long_mode(header_label, LV_LABEL_LONG_SCROLL_CIRCULAR);
    }
    // Get and style the chevron first
    lv_obj_t* back_chevron = lv_menu_get_main_header_back_button(menu);
    lv_obj_set_style_text_font(back_chevron, &lv_font_montserrat_32, 0);
    lv_obj_set_ext_click_area(back_chevron, 200);
    lv_obj_set_style_text_color(back_chevron, lv_color_hex(THEME_COLOR_TEXT_SECONDARY), 0);
    lv_obj_set_style_min_height(back_chevron, title_target_height, 0);
    lv_obj_set_style_pad_top(back_chevron, title_padding, 0);
    lv_obj_set_style_pad_bottom(back_chevron, title_padding, 0);

    // Force layout update to get proper chevron dimensions
    lv_obj_update_layout(header);

    // Create spacer using chevron's actual size
    // Spacer is used to center name of the page name in the header
    lv_obj_t* spacer = lv_obj_create(header);
    // Reserve room on the right for the status-icon group so the centered title
    // does not run under the warning/WiFi/Bluetooth icons.
    lv_obj_set_size(spacer, 90, lv_obj_get_height(back_chevron));
    lv_obj_set_style_bg_opa(spacer, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(spacer, 0, 0);
    lv_obj_clear_flag(spacer, LV_OBJ_FLAG_SCROLLABLE);

    // Create main page last
    lv_obj_t* main_page = lv_menu_page_create(menu, "Menu");
    lv_obj_set_layout(main_page, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(main_page, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(main_page, 0, 0);
    lv_obj_set_style_pad_gap(main_page, 0, 0);
    lv_obj_set_scroll_dir(main_page, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(main_page, LV_SCROLLBAR_MODE_AUTO);

    // Create sub-pages with titles
    info_page = lv_menu_page_create(menu, "Info");
    create_info_page(info_page);

    bluetooth_page = lv_menu_page_create(menu, "Bluetooth");
    create_bluetooth_page(bluetooth_page);

    wifi_page = lv_menu_page_create(menu, "WiFi");
    create_wifi_page(wifi_page);

    display_page = lv_menu_page_create(menu, "Display");
    create_display_page(display_page);
    
    grind_mode_page = lv_menu_page_create(menu, "Grind");
    create_grind_mode_page(grind_mode_page);
    
    scale_page = lv_menu_page_create(menu, "Scale");
    create_scale_page(scale_page);

    data_page = lv_menu_page_create(menu, "Logs");
    create_data_page(data_page);

    stats_page = lv_menu_page_create(menu, "Stats");
    create_stats_page(stats_page);

    diagnostics_page = lv_menu_page_create(menu, "Diagnostics");
    create_diagnostics_page(diagnostics_page);

    // ---------------------------------------------------------------
    // Segmented Hub: segment control (Tools/Settings/System) + 3 lists.
    // ---------------------------------------------------------------
    // Two-level drill-down (no tab control):
    //   Level 1 (this main page): Tools / Settings / System
    //   Level 2: each opens its own list page; back returns to level 1.
    // Rows are large and grow to fill the vertical space.
    // ---------------------------------------------------------------
    using ET = EventBridgeLVGL::EventType;
    auto style_list = [](lv_obj_t* p) {
        lv_obj_set_layout(p, LV_LAYOUT_FLEX);
        lv_obj_set_flex_flow(p, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_all(p, 0, 0);
        lv_obj_set_style_pad_row(p, 0, 0);
        lv_obj_set_style_pad_hor(p, 6, 0);
        lv_obj_set_scrollbar_mode(p, LV_SCROLLBAR_MODE_OFF);
        lv_obj_add_flag(p, LV_OBJ_FLAG_SCROLL_MOMENTUM);
    };
    style_list(main_page);

    // Level-2 category pages.
    lv_obj_t* tools_page = lv_menu_page_create(menu, "Tools");
    lv_obj_t* settings_page = lv_menu_page_create(menu, "Settings");
    lv_obj_t* system_page = lv_menu_page_create(menu, "System");
    style_list(tools_page);
    style_list(settings_page);
    style_list(system_page);

    auto nav = [&](lv_obj_t* list, const lv_image_dsc_t* ic, const char* lbl, lv_obj_t* page) {
        lv_obj_t* r = create_hub_row(list, ic, lbl, nullptr, HUB_NAV, nullptr);
        lv_menu_set_load_page_event(menu, r, page);
        return r;
    };
    auto action = [&](lv_obj_t* list, const lv_image_dsc_t* ic, const char* lbl, ET ev) {
        lv_obj_t* r = create_hub_row(list, ic, lbl, nullptr, HUB_NAV, nullptr);
        lv_obj_add_event_cb(r, EventBridgeLVGL::dispatch_event, LV_EVENT_CLICKED,
                            reinterpret_cast<void*>(static_cast<intptr_t>(ev)));
        return r;
    };

    // Level 1 — three big category rows.
    nav(main_page, &gbw_ic_gear,  "Tools",    tools_page);
    nav(main_page, &gbw_ic_tune,  "Settings", settings_page);
    nav(main_page, &gbw_ic_gauge, "System",   system_page);

    // Level 2 — Tools
    scale_item = nav(tools_page, &gbw_ic_scale, "Scale", scale_page);
    cal_button = action(tools_page, &gbw_ic_target, "Calibrate", ET::MENU_CALIBRATE);
    autotune_button = action(tools_page, &gbw_ic_pulse, "Tune Pulses", ET::MENU_AUTOTUNE);
    motor_test_button = action(tools_page, &gbw_ic_gear, "Motor Test", ET::MENU_MOTOR_TEST);

    // Level 2 — Settings (plain nav rows; the toggles/sliders live on the detail pages)
    nav(settings_page, &gbw_ic_bluetooth, "Bluetooth", bluetooth_page);
    nav(settings_page, &gbw_ic_wifi, "WiFi", wifi_page);
    nav(settings_page, &gbw_ic_sun, "Display", display_page);
    nav(settings_page, &gbw_ic_tune, "Grind", grind_mode_page);

    // Level 2 — System (short labels so they fit one line)
    nav(system_page, &gbw_ic_gauge, "Diagnostics", diagnostics_page);
    nav(system_page, &gbw_ic_info, "Info", info_page);
    nav(system_page, &gbw_ic_doc, "Logs", data_page);
    nav(system_page, &gbw_ic_chart, "Stats", stats_page);

    // Set main page as active (menu will be the landing page)
    lv_menu_set_page(menu, main_page);

    // Refresh lifetime/log statistics whenever the Data or Stats page is displayed
    auto changing_page_callback = [](lv_event_t * e) {
        MenuScreen * self = static_cast<MenuScreen*>(lv_event_get_user_data(e));
        lv_obj_t * menu = static_cast<lv_obj_t *>(lv_event_get_target(e));
        lv_obj_t * cur = lv_menu_get_cur_main_page(menu);
        if (cur == self->data_page || cur == self->stats_page) {
            self->refresh_statistics();
        }

        bool on_scale = (cur == self->scale_page);
        if (on_scale) {
            if (!self->scale_active) {
                self->scale_active = true;
                self->reset_scale_display();
                EventBridgeLVGL::handle_event(EventBridgeLVGL::EventType::MENU_SCALE_OPEN, e);
            }
        } else if (self->scale_active) {
            self->scale_active = false;
        }
    };

    lv_obj_add_event_cb(menu, changing_page_callback, LV_EVENT_VALUE_CHANGED, this);

    // Kill rubber-band over-scroll across every menu page/row at once.
    disable_elastic_scroll(screen);

    LOG_BLE("[%lums MENU] Menu UI created successfully\n", millis());
}

lv_obj_t* MenuScreen::create_hub_row(lv_obj_t* list, const lv_image_dsc_t* icon,
                                     const char* label, const char* sub, HubRowKind kind,
                                     lv_obj_t** out_control, lv_obj_t** out_sub_label) {
    lv_obj_t* row = lv_obj_create(list);
    lv_obj_set_width(row, LV_PCT(100));
    // Fixed height so four rows fit the viewport without scrolling and spacing
    // stays uniform across pages with 3 or 4 items.
    lv_obj_set_height(row, 90);
    lv_obj_set_layout(row, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(row, kind == HUB_SLIDER ? LV_FLEX_FLOW_ROW_WRAP : LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_hor(row, 12, 0);
    lv_obj_set_style_pad_ver(row, 6, 0);
    lv_obj_set_style_pad_column(row, 10, 0);
    lv_obj_set_style_pad_row(row, 4, 0);
    lv_obj_set_style_radius(row, 0, 0);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
    // Press feedback
    lv_obj_set_style_bg_color(row, lv_color_hex(THEME_COLOR_NEUTRAL), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(row, 70, LV_STATE_PRESSED);
    // Hairline divider (bottom)
    lv_obj_set_style_border_color(row, lv_color_hex(THEME_COLOR_TEXT_SECONDARY), 0);
    lv_obj_set_style_border_opa(row, 40, 0);
    lv_obj_set_style_border_width(row, 1, 0);
    lv_obj_set_style_border_side(row, LV_BORDER_SIDE_BOTTOM, 0);

    // Icon (recolored line-image)
    lv_obj_t* ic = lv_image_create(row);
    lv_image_set_src(ic, icon);
    lv_obj_set_style_image_recolor(ic, lv_color_hex(THEME_COLOR_TEXT_PRIMARY), 0);
    lv_obj_set_style_image_recolor_opa(ic, LV_OPA_COVER, 0);
    lv_obj_clear_flag(ic, LV_OBJ_FLAG_CLICKABLE);

    // Label: directly in the row (no nested body / no sub-line) and large for
    // readability — the label uses the full available width.
    (void)sub;
    lv_obj_t* lbl = lv_label_create(row);
    lv_label_set_text(lbl, label);
    lv_obj_set_flex_grow(lbl, 1);
    // Larger text for readability; labels that don't fit one line scroll back and
    // forth (marquee) instead of wrapping or being truncated.
    lv_label_set_long_mode(lbl, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_32, 0);
    lv_obj_set_style_text_color(lbl, lv_color_hex(THEME_COLOR_TEXT_PRIMARY), 0);
    lv_obj_clear_flag(lbl, LV_OBJ_FLAG_CLICKABLE);

    // Trailing control
    if (kind == HUB_NAV) {
        lv_obj_t* chev = lv_label_create(row);
        lv_label_set_text(chev, LV_SYMBOL_RIGHT);
        lv_obj_set_style_text_font(chev, &lv_font_montserrat_32, 0);
        lv_obj_set_style_text_color(chev, lv_color_hex(THEME_COLOR_SECONDARY), 0);
        lv_obj_clear_flag(chev, LV_OBJ_FLAG_CLICKABLE);
    } else if (kind == HUB_TOGGLE) {
        lv_obj_t* sw = lv_switch_create(row);
        lv_obj_set_size(sw, 46, 28);
        lv_obj_set_style_bg_color(sw, lv_color_hex(THEME_COLOR_SUCCESS), LV_PART_INDICATOR | LV_STATE_CHECKED);
        if (out_control) *out_control = sw;
    } else { // HUB_SLIDER: value label on line 1, slider wraps to line 2 (full width)
        lv_obj_t* val = lv_label_create(row);
        lv_label_set_text(val, "");
        lv_obj_set_style_text_font(val, &lv_font_montserrat_24, 0);
        lv_obj_set_style_text_color(val, lv_color_hex(THEME_COLOR_PRIMARY), 0);
        if (out_sub_label) *out_sub_label = val;
        lv_obj_t* sld = lv_slider_create(row);
        lv_obj_set_width(sld, LV_PCT(100));
        lv_obj_set_style_margin_left(sld, 37, 0);   // align under the body (past the icon)
        lv_obj_set_style_bg_color(sld, lv_color_hex(THEME_COLOR_NEUTRAL), LV_PART_MAIN);
        lv_obj_set_style_bg_color(sld, lv_color_hex(THEME_COLOR_ACCENT), LV_PART_INDICATOR);
        lv_obj_set_style_bg_color(sld, lv_color_hex(THEME_COLOR_TEXT_PRIMARY), LV_PART_KNOB);
        if (out_control) *out_control = sld;
    }
    return row;
}

// ---------------------------------------------------------------------------
// Flat settings component kit. Shares the hub-row look (flat on black, hairline
// bottom divider, montserrat_28) so every detail sub-page matches the
// Tools/Settings/System hub. Widget pointers/events are wired by the callers.
// ---------------------------------------------------------------------------
static void style_flat_row(lv_obj_t* row) {
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_height(row, LV_SIZE_CONTENT);
    lv_obj_set_style_radius(row, 0, 0);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_pad_hor(row, 12, 0);
    lv_obj_set_style_pad_ver(row, 14, 0);
    lv_obj_set_style_pad_gap(row, 10, 0);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    // Hairline bottom divider (same token as the hub rows).
    lv_obj_set_style_border_color(row, lv_color_hex(THEME_COLOR_TEXT_SECONDARY), 0);
    lv_obj_set_style_border_opa(row, 40, 0);
    lv_obj_set_style_border_width(row, 1, 0);
    lv_obj_set_style_border_side(row, LV_BORDER_SIDE_BOTTOM, 0);
}

lv_obj_t* MenuScreen::create_section_header(lv_obj_t* parent, const char* text) {
    lv_obj_t* h = lv_label_create(parent);
    lv_label_set_text(h, text);
    lv_obj_set_width(h, LV_PCT(100));
    lv_obj_set_style_text_font(h, &lv_font_montserrat_28, 0);
    lv_obj_set_style_text_color(h, lv_color_hex(THEME_COLOR_TEXT_SECONDARY), 0);
    lv_obj_set_style_pad_top(h, 18, 0);
    lv_obj_set_style_pad_bottom(h, 8, 0);
    lv_obj_set_style_pad_left(h, 12, 0);
    lv_obj_set_style_border_color(h, lv_color_hex(THEME_COLOR_TEXT_SECONDARY), 0);
    lv_obj_set_style_border_opa(h, 40, 0);
    lv_obj_set_style_border_width(h, 1, 0);
    lv_obj_set_style_border_side(h, LV_BORDER_SIDE_BOTTOM, 0);
    return h;
}

lv_obj_t* MenuScreen::create_flat_toggle_row(lv_obj_t* parent, const char* text, lv_obj_t** out_toggle) {
    lv_obj_t* row = lv_obj_create(parent);
    style_flat_row(row);
    lv_obj_set_layout(row, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t* lbl = lv_label_create(row);
    lv_label_set_text(lbl, text);
    lv_obj_set_flex_grow(lbl, 1);
    lv_label_set_long_mode(lbl, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_32, 0);  // match the menu rows
    lv_obj_set_style_text_color(lbl, lv_color_hex(THEME_COLOR_TEXT_PRIMARY), 0);
    lv_obj_clear_flag(lbl, LV_OBJ_FLAG_CLICKABLE);

    *out_toggle = lv_switch_create(row);
    lv_obj_set_size(*out_toggle, 80, 44);  // larger, easier touch target (uniform everywhere)
    lv_obj_set_ext_click_area(*out_toggle, 20);
    lv_obj_set_style_bg_color(*out_toggle, lv_color_hex(THEME_COLOR_SUCCESS),
                              LV_PART_INDICATOR | LV_STATE_CHECKED);
    return row;
}

lv_obj_t* MenuScreen::create_flat_slider_row(lv_obj_t* parent, const char* text,
                                             lv_obj_t** out_label, lv_obj_t** out_slider,
                                             lv_color_t color, uint32_t min, uint32_t max) {
    lv_obj_t* row = lv_obj_create(parent);
    style_flat_row(row);
    lv_obj_set_layout(row, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_gap(row, 14, 0);

    *out_label = lv_label_create(row);
    lv_label_set_text(*out_label, text);
    lv_obj_set_style_text_font(*out_label, &lv_font_montserrat_32, 0);  // match the menu rows
    lv_obj_set_style_text_color(*out_label, lv_color_hex(THEME_COLOR_TEXT_PRIMARY), 0);

    *out_slider = lv_slider_create(row);
    lv_obj_set_width(*out_slider, LV_PCT(100));
    lv_obj_set_height(*out_slider, 28);  // taller bar -> easier to hit by touch
    lv_obj_set_ext_click_area(*out_slider, 20);
    lv_slider_set_range(*out_slider, min, max);
    lv_obj_set_style_bg_color(*out_slider, lv_color_hex(THEME_COLOR_NEUTRAL), LV_PART_MAIN);
    lv_obj_set_style_bg_color(*out_slider, color, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(*out_slider, lv_color_hex(THEME_COLOR_TEXT_PRIMARY), LV_PART_KNOB);
    return row;
}

lv_obj_t* MenuScreen::create_flat_action_button(lv_obj_t* parent, const char* text, lv_color_t color) {
    lv_obj_t* btn = lv_btn_create(parent);
    lv_obj_set_width(btn, LV_PCT(92));
    lv_obj_set_height(btn, 64);
    lv_obj_set_style_radius(btn, 16, 0);
    lv_obj_set_style_margin_top(btn, 14, 0);
    // Outlined style: transparent fill, colored border + label; fills on press.
    lv_obj_set_style_bg_opa(btn, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_color(btn, color, 0);
    lv_obj_set_style_border_width(btn, 2, 0);
    lv_obj_set_style_border_opa(btn, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(btn, color, LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(btn, 80, LV_STATE_PRESSED);

    lv_obj_t* lbl = lv_label_create(btn);
    lv_label_set_text(lbl, text);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_24, 0);
    lv_obj_set_style_text_color(lbl, color, 0);
    lv_obj_center(lbl);
    return btn;
}

void MenuScreen::create_info_page(lv_obj_t* parent) {
    lv_obj_set_layout(parent, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(parent, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(parent, 0, 0);
    
    // Enable vertical scrolling for the info page content
    lv_obj_set_scroll_dir(parent, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(parent, LV_SCROLLBAR_MODE_AUTO);

    char build_info[64];
    snprintf(build_info, sizeof(build_info), "#%d", BUILD_NUMBER);

    create_description_label(parent, "Device metrics and current status snapshot.");

    create_static_data_label(parent, "Firmware:", "v" BUILD_FIRMWARE_VERSION);
    create_static_data_label(parent, "Build:", build_info);    
    
    create_separator(parent);
    
    create_data_label(parent, "Instant:", &instant_label);
    create_data_label(parent, "Samples:", &samples_label);
    create_data_label(parent, "Raw:", &raw_label);

    create_separator(parent);
   
    create_data_label(parent, "Uptime:", &uptime_label);
    create_data_label(parent, "RAM:", &memory_label);
}


void MenuScreen::create_bluetooth_page(lv_obj_t* parent) {
    lv_obj_set_layout(parent, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(parent, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    // Enable vertical scrolling on the menu page
    lv_obj_set_scroll_dir(parent, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(parent, LV_SCROLLBAR_MODE_AUTO);

    create_flat_toggle_row(parent, "Enabled", &ble_toggle);
    create_flat_toggle_row(parent, "Startup", &ble_startup_toggle);

    create_section_header(parent, "Status");

    // BLE Status label (left-aligned, full width)
    ble_status_label = lv_label_create(parent);
    lv_label_set_text(ble_status_label, "Bluetooth: Disabled");
    lv_obj_set_width(ble_status_label, LV_PCT(100));
    lv_obj_set_style_pad_left(ble_status_label, 12, 0);
    lv_obj_set_style_pad_top(ble_status_label, 10, 0);
    lv_obj_set_style_text_font(ble_status_label, &lv_font_montserrat_28, 0);
    lv_obj_set_style_text_color(ble_status_label, lv_color_hex(THEME_COLOR_TEXT_SECONDARY), 0);
    lv_obj_clear_flag(ble_status_label, LV_OBJ_FLAG_SCROLLABLE);

    // BLE Timer label
    ble_timer_label = lv_label_create(parent);
    lv_label_set_text(ble_timer_label, "");
    lv_obj_set_width(ble_timer_label, LV_PCT(100));
    lv_obj_set_style_pad_left(ble_timer_label, 12, 0);
    lv_obj_set_style_pad_top(ble_timer_label, 6, 0);
    lv_obj_set_style_text_font(ble_timer_label, &lv_font_montserrat_28, 0);
    lv_obj_set_style_text_color(ble_timer_label, lv_color_hex(THEME_COLOR_WARNING), 0);
    lv_obj_clear_flag(ble_timer_label, LV_OBJ_FLAG_SCROLLABLE);

    // Register events for the toggles (done here because widgets are created lazily)
    using ET = EventBridgeLVGL::EventType;
    if (ble_toggle) {
        lv_obj_add_event_cb(ble_toggle, EventBridgeLVGL::dispatch_event, LV_EVENT_VALUE_CHANGED,
                           reinterpret_cast<void*>(static_cast<intptr_t>(ET::BLE_TOGGLE)));
    }
    if (ble_startup_toggle) {
        lv_obj_add_event_cb(ble_startup_toggle, EventBridgeLVGL::dispatch_event, LV_EVENT_VALUE_CHANGED,
                           reinterpret_cast<void*>(static_cast<intptr_t>(ET::BLE_STARTUP_TOGGLE)));
    }
}

void MenuScreen::create_wifi_page(lv_obj_t* parent) {
    lv_obj_set_layout(parent, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(parent, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scroll_dir(parent, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(parent, LV_SCROLLBAR_MODE_AUTO);

    // Status block on top: left-aligned, gold, stacked (no room side-by-side).
    create_section_header(parent, "Status");
    auto make_status_label = [parent](lv_obj_t** out, const char* initial) {
        *out = lv_label_create(parent);
        lv_label_set_text(*out, initial);
        lv_obj_set_width(*out, LV_PCT(100));
        lv_obj_set_style_pad_left(*out, 12, 0);
        lv_obj_set_style_pad_top(*out, 6, 0);
        lv_obj_set_style_text_font(*out, &lv_font_montserrat_28, 0);
        lv_obj_set_style_text_color(*out, lv_color_hex(THEME_COLOR_WARNING), 0);
        lv_label_set_long_mode(*out, LV_LABEL_LONG_SCROLL_CIRCULAR);
        lv_obj_clear_flag(*out, LV_OBJ_FLAG_SCROLLABLE);
    };
    make_status_label(&wifi_status_label, "Status: Off");
    make_status_label(&wifi_ssid_label, "SSID: -");
    make_status_label(&wifi_ip_label, "IP: -");

    // Connection toggles
    create_section_header(parent, "Connection");
    create_flat_toggle_row(parent, "Enabled", &wifi_enable_toggle);
    create_flat_toggle_row(parent, "Startup", &wifi_startup_toggle);

    // Management actions. Full SSID/password entry happens via the web interface;
    // on the small touch screen we expose status plus the common actions.
    wifi_setup_button = create_flat_action_button(parent, "Start setup AP", lv_color_hex(THEME_COLOR_ACCENT));
    wifi_forget_button = create_flat_action_button(parent, "Forget network", lv_color_hex(THEME_COLOR_WARNING));

    using ET = EventBridgeLVGL::EventType;
    if (wifi_enable_toggle) {
        lv_obj_add_event_cb(wifi_enable_toggle, EventBridgeLVGL::dispatch_event, LV_EVENT_VALUE_CHANGED,
                           reinterpret_cast<void*>(static_cast<intptr_t>(ET::WIFI_TOGGLE)));
    }
    if (wifi_startup_toggle) {
        lv_obj_add_event_cb(wifi_startup_toggle, EventBridgeLVGL::dispatch_event, LV_EVENT_VALUE_CHANGED,
                           reinterpret_cast<void*>(static_cast<intptr_t>(ET::WIFI_STARTUP_TOGGLE)));
    }
    if (wifi_setup_button) {
        lv_obj_add_event_cb(wifi_setup_button, EventBridgeLVGL::dispatch_event, LV_EVENT_CLICKED,
                           reinterpret_cast<void*>(static_cast<intptr_t>(ET::WIFI_SETUP_AP)));
    }
    if (wifi_forget_button) {
        lv_obj_add_event_cb(wifi_forget_button, EventBridgeLVGL::dispatch_event, LV_EVENT_CLICKED,
                           reinterpret_cast<void*>(static_cast<intptr_t>(ET::WIFI_FORGET)));
    }
}

void MenuScreen::update_wifi_status() {
    if (wifi_enable_toggle) {
        if (wifi_manager.is_enabled()) lv_obj_add_state(wifi_enable_toggle, LV_STATE_CHECKED);
        else lv_obj_clear_state(wifi_enable_toggle, LV_STATE_CHECKED);
    }
    if (wifi_startup_toggle) {
        if (settings_service.get_bool("wifi_startup")) lv_obj_add_state(wifi_startup_toggle, LV_STATE_CHECKED);
        else lv_obj_clear_state(wifi_startup_toggle, LV_STATE_CHECKED);
    }

    const char* state = wifi_manager.is_connected() ? "Connected"
                       : wifi_manager.is_setup_ap() ? "Setup AP"
                       : wifi_manager.is_enabled()  ? "Connecting"
                                                    : "Off";
    // Inline hub switch + sub-label sync
    if (hub_wifi_sw_) {
        if (wifi_manager.is_enabled()) lv_obj_add_state(hub_wifi_sw_, LV_STATE_CHECKED);
        else lv_obj_clear_state(hub_wifi_sw_, LV_STATE_CHECKED);
    }
    if (hub_wifi_sub_) lv_label_set_text(hub_wifi_sub_, state);

    char buf[64];
    if (wifi_status_label) {
        snprintf(buf, sizeof(buf), "Status: %s (%s)", state, wifi_manager.get_mode_string());
        lv_label_set_text(wifi_status_label, buf);
    }
    if (wifi_ssid_label) {
        String ssid = wifi_manager.get_ssid();
        snprintf(buf, sizeof(buf), "SSID: %s", ssid.length() ? ssid.c_str() : "-");
        lv_label_set_text(wifi_ssid_label, buf);
    }
    if (wifi_ip_label) {
        String ip = wifi_manager.get_ip();
        snprintf(buf, sizeof(buf), "IP: %s", ip.length() ? ip.c_str() : "-");
        lv_label_set_text(wifi_ip_label, buf);
    }
}

void MenuScreen::create_display_page(lv_obj_t* parent) {
    lv_obj_set_layout(parent, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(parent, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    // Enable vertical scrolling on the menu page
    lv_obj_set_scroll_dir(parent, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(parent, LV_SCROLLBAR_MODE_AUTO);

    create_flat_slider_row(parent, "Brightness", &brightness_normal_label, &brightness_normal_slider);
    create_flat_slider_row(parent, "Screensaver", &brightness_screensaver_label, &brightness_screensaver_slider, lv_color_hex(THEME_COLOR_WARNING));

    // Register events for the sliders (done here because widgets are created lazily)
    using ET = EventBridgeLVGL::EventType;
    if (brightness_normal_slider) {
        lv_obj_add_event_cb(brightness_normal_slider, EventBridgeLVGL::dispatch_event, LV_EVENT_VALUE_CHANGED,
                           reinterpret_cast<void*>(static_cast<intptr_t>(ET::BRIGHTNESS_NORMAL_SLIDER)));
        lv_obj_add_event_cb(brightness_normal_slider, EventBridgeLVGL::dispatch_event, LV_EVENT_RELEASED,
                           reinterpret_cast<void*>(static_cast<intptr_t>(ET::BRIGHTNESS_NORMAL_SLIDER_RELEASED)));
    }
    if (brightness_screensaver_slider) {
        lv_obj_add_event_cb(brightness_screensaver_slider, EventBridgeLVGL::dispatch_event, LV_EVENT_VALUE_CHANGED,
                           reinterpret_cast<void*>(static_cast<intptr_t>(ET::BRIGHTNESS_SCREENSAVER_SLIDER)));
        lv_obj_add_event_cb(brightness_screensaver_slider, EventBridgeLVGL::dispatch_event, LV_EVENT_RELEASED,
                           reinterpret_cast<void*>(static_cast<intptr_t>(ET::BRIGHTNESS_SCREENSAVER_SLIDER_RELEASED)));
    }
}


// Callback for grind mode radio button selection
static void grind_mode_callback(int selected_index, void* user_data) {
    // Trigger the event system instead of handling directly
    EventBridgeLVGL::handle_event(EventBridgeLVGL::EventType::GRIND_MODE_RADIO_BUTTON, nullptr);
}

// Callback for grinder purge mode radio button selection
static void grinder_purge_mode_callback(int selected_index, void* user_data) {
    // Trigger the event system instead of handling directly
    EventBridgeLVGL::handle_event(EventBridgeLVGL::EventType::GRINDER_PURGE_MODE_RADIO_BUTTON, nullptr);
}

// Grind becomes a category list (like Tools/Settings/System): three nav rows,
// each opening its own sub-page. Back returns here.
void MenuScreen::create_grind_mode_page(lv_obj_t* parent) {
    lv_obj_set_layout(parent, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(parent, 0, 0);
    lv_obj_set_style_pad_row(parent, 0, 0);
    lv_obj_set_style_pad_hor(parent, 6, 0);
    lv_obj_set_scrollbar_mode(parent, LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_flag(parent, LV_OBJ_FLAG_SCROLL_MOMENTUM);

    // Build the three sub-pages.
    grind_mode_sub_page = lv_menu_page_create(menu, "Mode");
    create_grind_mode_sub_page(grind_mode_sub_page);
    grind_automation_page = lv_menu_page_create(menu, "Automation");
    create_grind_automation_page(grind_automation_page);
    grind_purging_page = lv_menu_page_create(menu, "Purging");
    create_grind_purging_page(grind_purging_page);

    // Nav rows -> sub-pages.
    lv_obj_t* r;
    r = create_hub_row(parent, &gbw_ic_tune, "Mode", nullptr, HUB_NAV, nullptr);
    lv_menu_set_load_page_event(menu, r, grind_mode_sub_page);
    r = create_hub_row(parent, &gbw_ic_gear, "Automation", nullptr, HUB_NAV, nullptr);
    lv_menu_set_load_page_event(menu, r, grind_automation_page);
    r = create_hub_row(parent, &gbw_ic_scale, "Purging", nullptr, HUB_NAV, nullptr);
    lv_menu_set_load_page_event(menu, r, grind_purging_page);
}

void MenuScreen::create_grind_mode_sub_page(lv_obj_t* parent) {
    lv_obj_set_layout(parent, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(parent, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scroll_dir(parent, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(parent, LV_SCROLLBAR_MODE_AUTO);

    create_section_header(parent, "Mode Selection");
    const char* grind_modes[] = {"Weight", "Time"};
    grind_mode_radio_group = create_radio_button_group(
        parent, grind_modes, 2, LV_FLEX_FLOW_ROW, 0, 135, 100, grind_mode_callback, this);

    create_description_label(parent, "Enable swiping vertically to switch between Weight/Time modes.");
    create_flat_toggle_row(parent, "Swipe", &grind_mode_swipe_toggle);

    using ET = EventBridgeLVGL::EventType;
    if (grind_mode_swipe_toggle) {
        lv_obj_add_event_cb(grind_mode_swipe_toggle, EventBridgeLVGL::dispatch_event, LV_EVENT_VALUE_CHANGED,
                           reinterpret_cast<void*>(static_cast<intptr_t>(ET::GRIND_MODE_SWIPE_TOGGLE)));
    }
}

void MenuScreen::create_grind_automation_page(lv_obj_t* parent) {
    lv_obj_set_layout(parent, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(parent, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scroll_dir(parent, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(parent, LV_SCROLLBAR_MODE_AUTO);

    create_description_label(parent, "Start the selected profile as soon as the cup lands on the scale.");
    create_flat_toggle_row(parent, "Start", &auto_start_toggle);
    create_description_label(parent, "Exit the completion screen once that cup weight drops away.");
    create_flat_toggle_row(parent, "Return", &auto_return_toggle);

    using ET = EventBridgeLVGL::EventType;
    if (auto_start_toggle) {
        lv_obj_add_event_cb(auto_start_toggle, EventBridgeLVGL::dispatch_event, LV_EVENT_VALUE_CHANGED,
                           reinterpret_cast<void*>(static_cast<intptr_t>(ET::AUTO_START_TOGGLE)));
    }
    if (auto_return_toggle) {
        lv_obj_add_event_cb(auto_return_toggle, EventBridgeLVGL::dispatch_event, LV_EVENT_VALUE_CHANGED,
                           reinterpret_cast<void*>(static_cast<intptr_t>(ET::AUTO_RETURN_TOGGLE)));
    }
}

void MenuScreen::create_grind_purging_page(lv_obj_t* parent) {
    lv_obj_set_layout(parent, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(parent, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scroll_dir(parent, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(parent, LV_SCROLLBAR_MODE_AUTO);

    create_section_header(parent, "Mode");
    create_description_label(parent, "Decide what to do with the grinded coffee after the grinder is primed.");
    const char* grinder_purge_modes[] = {"Keep", "Remove"};
    grinder_purge_mode_radio_group = create_radio_button_group(
        parent, grinder_purge_modes, 2, LV_FLEX_FLOW_ROW, 1, 135, 100, grinder_purge_mode_callback, this);

    create_description_label(parent, "Purge amount is a minimum target, not an exact goal.");
    const uint32_t slider_min_units = static_cast<uint32_t>(GRIND_PURGE_AMOUNT_MIN_G * kPurgeSliderScale + 0.5f);
    const uint32_t slider_max_units = static_cast<uint32_t>(GRIND_PURGE_AMOUNT_MAX_G * kPurgeSliderScale + 0.5f);
    create_flat_slider_row(parent, "Amount", &grinder_purge_amount_label, &grinder_purge_amount_slider,
                           lv_color_hex(THEME_COLOR_ACCENT), slider_min_units, slider_max_units);

    create_description_label(parent, "Set how long grounds stay fresh before showing purge prompt.");
    create_flat_slider_row(parent, "Freshness", &grind_freshness_hours_label, &grind_freshness_hours_slider,
                           lv_color_hex(THEME_COLOR_ACCENT), 0, 8);  // 9 positions (0-8)

    using ET = EventBridgeLVGL::EventType;
    if (grinder_purge_amount_slider) {
        lv_obj_add_event_cb(grinder_purge_amount_slider, EventBridgeLVGL::dispatch_event, LV_EVENT_VALUE_CHANGED,
                           reinterpret_cast<void*>(static_cast<intptr_t>(ET::GRINDER_PURGE_AMOUNT_SLIDER)));
        lv_obj_add_event_cb(grinder_purge_amount_slider, EventBridgeLVGL::dispatch_event, LV_EVENT_RELEASED,
                           reinterpret_cast<void*>(static_cast<intptr_t>(ET::GRINDER_PURGE_AMOUNT_SLIDER_RELEASED)));
    }
    if (grind_freshness_hours_slider) {
        lv_obj_add_event_cb(grind_freshness_hours_slider, EventBridgeLVGL::dispatch_event, LV_EVENT_VALUE_CHANGED,
                           reinterpret_cast<void*>(static_cast<intptr_t>(ET::GRIND_FRESHNESS_HOURS_SLIDER)));
        lv_obj_add_event_cb(grind_freshness_hours_slider, EventBridgeLVGL::dispatch_event, LV_EVENT_RELEASED,
                           reinterpret_cast<void*>(static_cast<intptr_t>(ET::GRIND_FRESHNESS_HOURS_SLIDER_RELEASED)));
    }
}

void MenuScreen::create_scale_page(lv_obj_t* parent) {
    lv_obj_set_layout(parent, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(parent, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(parent, 24, 0);
    lv_obj_set_style_pad_gap(parent, 28, 0);
    lv_obj_set_scrollbar_mode(parent, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_style_bg_opa(parent, LV_OPA_TRANSP, 0);

    lv_obj_t* subtitle = lv_label_create(parent);
    lv_label_set_text(subtitle, "Live weight");
    lv_obj_set_style_text_font(subtitle, &lv_font_montserrat_24, 0);
    lv_obj_set_style_text_color(subtitle, lv_color_hex(THEME_COLOR_TEXT_SECONDARY), 0);

    scale_weight_label = lv_label_create(parent);
    lv_label_set_text(scale_weight_label, "0.0g");
    lv_obj_set_style_text_font(scale_weight_label, &lv_font_montserrat_56, 0);
    lv_obj_set_style_text_color(scale_weight_label, lv_color_hex(THEME_COLOR_TEXT_PRIMARY), 0);
    lv_obj_set_style_text_align(scale_weight_label, LV_TEXT_ALIGN_CENTER, 0);

    lv_obj_t* spacer = lv_obj_create(parent);
    lv_obj_set_size(spacer, LV_PCT(100), 0);
    lv_obj_set_style_bg_opa(spacer, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(spacer, 0, 0);
    lv_obj_set_flex_grow(spacer, 1);

    scale_tare_button = create_button(parent, "TARE", lv_color_hex(THEME_COLOR_PRIMARY), 260, 80, &lv_font_montserrat_28);
    using ET = EventBridgeLVGL::EventType;
    if (scale_tare_button) {
        lv_obj_add_event_cb(scale_tare_button, EventBridgeLVGL::dispatch_event, LV_EVENT_CLICKED,
                           reinterpret_cast<void*>(static_cast<intptr_t>(ET::MENU_SCALE_TARE)));
    }
}

void MenuScreen::create_data_page(lv_obj_t* parent) {
    lv_obj_set_layout(parent, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(parent, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    
    // Enable vertical scrolling on the reset page
    lv_obj_set_scroll_dir(parent, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(parent, LV_SCROLLBAR_MODE_AUTO);

    create_description_label(parent, "Saved grind logs stored on the grinder for export/analysis.");

    create_flat_toggle_row(parent, "Logging", &logging_toggle);

    // Log data section
    create_section_header(parent, "Log Data");
    create_data_label(parent, "Sessions:", &sessions_label);
    create_data_label(parent, "Events:", &events_label);
    create_data_label(parent, "Metrics:", &measurements_label);

    // Reset section
    create_section_header(parent, "Reset");

    purge_button = create_flat_action_button(parent, "Purge Logs", lv_color_hex(THEME_COLOR_WARNING));
    reset_button = create_flat_action_button(parent, "Factory Reset", lv_color_hex(THEME_COLOR_ERROR));

    // Register events for the toggle and buttons (done here because widgets are created lazily)
    using ET = EventBridgeLVGL::EventType;
    if (logging_toggle) {
        lv_obj_add_event_cb(logging_toggle, EventBridgeLVGL::dispatch_event, LV_EVENT_VALUE_CHANGED,
                           reinterpret_cast<void*>(static_cast<intptr_t>(ET::LOGGING_TOGGLE)));
    }
    if (purge_button) {
        lv_obj_add_event_cb(purge_button, EventBridgeLVGL::dispatch_event, LV_EVENT_CLICKED,
                           reinterpret_cast<void*>(static_cast<intptr_t>(ET::MENU_PURGE)));
    }
    if (reset_button) {
        lv_obj_add_event_cb(reset_button, EventBridgeLVGL::dispatch_event, LV_EVENT_CLICKED,
                           reinterpret_cast<void*>(static_cast<intptr_t>(ET::MENU_RESET)));
    }
}

void MenuScreen::create_stats_page(lv_obj_t* parent) {
    lv_obj_set_layout(parent, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(parent, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_set_scroll_dir(parent, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(parent, LV_SCROLLBAR_MODE_AUTO);

    create_description_label(parent, "Lifetime totals for the grinder.");

    create_separator(parent, "Lifetime Statistics");
    create_data_label(parent, "Total Grinds:", &stat_total_grinds_label, true);
    create_data_label(parent, "Shots (S/D/C):", &stat_shots_label, true);
    create_data_label(parent, "Motor Runtime:", &stat_motor_runtime_label, true);
    create_data_label(parent, "Device Uptime:", &stat_device_uptime_label, true);
    create_data_label(parent, "Total Weight:", &stat_total_weight_label, true);
    create_data_label(parent, "Mode (W/T):", &stat_mode_grinds_label, true);
    create_data_label(parent, "Avg Accuracy:", &stat_avg_accuracy_label, true);
    create_data_label(parent, "Total Pulses:", &stat_total_pulses_label, true);

    refresh_stats_button = create_button(parent, "Refresh Stats");
    lv_obj_set_style_margin_top(refresh_stats_button, 10, 0);

    // Register event for the button (done here because widgets are created lazily)
    using ET = EventBridgeLVGL::EventType;
    if (refresh_stats_button) {
        lv_obj_add_event_cb(refresh_stats_button, EventBridgeLVGL::dispatch_event, LV_EVENT_CLICKED,
                           reinterpret_cast<void*>(static_cast<intptr_t>(ET::MENU_REFRESH_STATS)));
    }
}

void MenuScreen::create_diagnostics_page(lv_obj_t* parent) {
    lv_obj_set_layout(parent, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(parent, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(parent, 0, 0);

    // Enable vertical scrolling
    lv_obj_set_scroll_dir(parent, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(parent, LV_SCROLLBAR_MODE_AUTO);

    // Load Cell Status section
    create_section_header(parent, "Load Cell Status");

    // Status indicator
    create_data_label(parent, "Status:", &diag_status_label);

    // Calibration factor - stacked for long decimal values
    create_data_label(parent, "Cal. factor:", &diag_calibration_factor_label);

    // Info label (only shown when not calibrated)
    diag_info_label = lv_label_create(parent);
    lv_label_set_text(diag_info_label, "");
    lv_obj_set_style_text_font(diag_info_label, &lv_font_montserrat_24, 0);
    lv_obj_set_style_text_color(diag_info_label, lv_color_hex(THEME_COLOR_WARNING), 0);
    lv_obj_set_style_margin_top(diag_info_label, 10, 0);
    lv_obj_set_style_margin_bottom(diag_info_label, 10, 0);
    lv_label_set_long_mode(diag_info_label, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(diag_info_label, 260);
    lv_obj_add_flag(diag_info_label, LV_OBJ_FLAG_HIDDEN); // Hidden by default

    diag_reset_button = create_flat_action_button(parent, "Reset Diagnostics", lv_color_hex(THEME_COLOR_WARNING));

    // Noise Floor section
    create_section_header(parent, "Noise Floor");

    // Std dev readings (moved from System Info) - stacked for precision values
    create_data_label(parent, "Std Dev (g):", &diag_std_dev_g_label);
    create_data_label(parent, "Std Dev (ADC):", &diag_std_dev_adc_label);
    create_data_label(parent, "Noise level:", &diag_noise_level_label);

    // Static info label about calibration dependency
    lv_obj_t* cal_info = lv_label_create(parent);
    lv_label_set_text(cal_info, "Noise level readings depend on proper calibration.");
    lv_obj_set_style_text_font(cal_info, &lv_font_montserrat_24, 0);
    lv_obj_set_style_text_color(cal_info, lv_color_hex(THEME_COLOR_TEXT_SECONDARY), 0);
    lv_obj_set_style_margin_top(cal_info, 10, 0);
    lv_label_set_long_mode(cal_info, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(cal_info, 260);

    // Motor Response section
    create_section_header(parent, "Motor Response");

    // Motor latency
    create_data_label(parent, "Motor Latency:", &diag_motor_latency_label, true);

    // Register event for the button (done here because widgets are created lazily)
    using ET = EventBridgeLVGL::EventType;
    if (diag_reset_button) {
        lv_obj_add_event_cb(diag_reset_button, EventBridgeLVGL::dispatch_event, LV_EVENT_CLICKED,
                           reinterpret_cast<void*>(static_cast<intptr_t>(ET::MENU_DIAGNOSTIC_RESET)));
    }
}

void MenuScreen::show() {
    LOG_BLE("[%lums MENU] Showing menu screen\n", millis());

    lv_obj_clear_flag(screen, LV_OBJ_FLAG_HIDDEN);
    visible = true;
    update_ble_status();
    update_brightness_sliders();
    update_bluetooth_startup_toggle();
    update_logging_toggle();
    update_grind_mode_toggles();
    update_wifi_status();

    LOG_BLE("[%lums MENU] Menu screen shown successfully\n", millis());
}

void MenuScreen::hide() {
    if (!visible) {
        return; // Already hidden, nothing to do
    }

    LOG_BLE("[%lums MENU] Hiding menu screen\n", millis());

    // Keep the menu in memory for instant access next time
    // Just hide the screen instead of deleting the menu
    lv_obj_add_flag(screen, LV_OBJ_FLAG_HIDDEN);
    visible = false;
    LOG_BLE("[%lums MENU] Menu screen hidden successfully\n", millis());
}

void MenuScreen::update_info(const WeightSensor* weight_sensor, unsigned long uptime_ms, size_t free_heap) {
    if (!visible) return;

    set_label_text_float(instant_label, weight_sensor->get_instant_weight(), "g");
    set_label_text_int(samples_label, weight_sensor->get_sample_count());
    set_label_text_int(raw_label, weight_sensor->get_raw_adc_instant());

    // Update uptime - use compact format to avoid horizontal scrolling
    unsigned long seconds = uptime_ms / 1000;
    unsigned long hours = seconds / 3600;
    unsigned long minutes = (seconds % 3600) / 60;
    seconds = seconds % 60;

    char uptime_text[48];
    snprintf(uptime_text, sizeof(uptime_text), "%02lu:%02lu:%02lu", hours, minutes, seconds);
    lv_label_set_text(uptime_label, uptime_text);

    set_label_text_int(memory_label, free_heap / 1024, "kB");
}

void MenuScreen::update_diagnostics(WeightSensor* weight_sensor) {
    if (!visible || !diagnostics_controller) return;

    // Update standard deviations only every 1 second to reduce noise
    static unsigned long last_std_dev_update = 0;
    unsigned long now = millis();
    if (now - last_std_dev_update >= 1000) {  // Update every 1 second
        last_std_dev_update = now;

        // Get standard deviations using same window as grind control precision settling
        float std_dev_g = weight_sensor->get_standard_deviation_g(GRIND_SCALE_PRECISION_SETTLING_TIME_MS);  // 500ms window
        int32_t std_dev_adc = weight_sensor->get_standard_deviation_adc(GRIND_SCALE_PRECISION_SETTLING_TIME_MS);  // 500ms window

        char std_dev_g_text[32];
        snprintf(std_dev_g_text, sizeof(std_dev_g_text), "%.4f", std_dev_g);
        lv_label_set_text(diag_std_dev_g_label, std_dev_g_text);

        set_label_text_int(diag_std_dev_adc_label, std_dev_adc);

        // Check noise level using WeightSensor diagnostic method
        bool noise_acceptable = weight_sensor->noise_level_diagnostic();

        // Update noise level indicator
        if (noise_acceptable) {
            lv_label_set_text(diag_noise_level_label, "OK");
            lv_obj_set_style_text_color(diag_noise_level_label, lv_color_hex(THEME_COLOR_TEXT_SECONDARY), 0);
        } else {
            lv_label_set_text(diag_noise_level_label, "Too High");
            lv_obj_set_style_text_color(diag_noise_level_label, lv_color_hex(THEME_COLOR_ERROR), 0);
        }
    }

    // Update calibration factor
    float cal_factor = weight_sensor->get_calibration_factor();
    char cal_factor_text[32];
    snprintf(cal_factor_text, sizeof(cal_factor_text), "%.2f", cal_factor);
    lv_label_set_text(diag_calibration_factor_label, cal_factor_text);

    // Update motor latency
    if (grind_controller) {
        float motor_latency = grind_controller->get_motor_response_latency();
        char latency_text[32];
        snprintf(latency_text, sizeof(latency_text), "%.0f ms", motor_latency);
        lv_label_set_text(diag_motor_latency_label, latency_text);
    } else {
        lv_label_set_text(diag_motor_latency_label, "-- ms");
    }

    // Get highest priority diagnostic
    DiagnosticCode diagnostic = diagnostics_controller->get_highest_priority_warning();

    // Update status label
    if (diagnostic == DiagnosticCode::NONE) {
        lv_label_set_text(diag_status_label, "OK");
        lv_obj_set_style_text_color(diag_status_label, lv_color_hex(THEME_COLOR_SUCCESS), 0);
        lv_obj_add_flag(diag_info_label, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_label_set_text(diag_status_label, LV_SYMBOL_WARNING " Warning");
        lv_obj_set_style_text_color(diag_status_label, lv_color_hex(THEME_COLOR_WARNING), 0);

        // Show appropriate warning message
        if (diagnostic == DiagnosticCode::LOAD_CELL_NOT_CALIBRATED) {
            lv_label_set_text(diag_info_label, "Loadcell not calibrated");
            lv_obj_clear_flag(diag_info_label, LV_OBJ_FLAG_HIDDEN);
        } else {
            // For future noise/mechanical warnings, show in info label
            const char* message = diagnostics_controller->get_diagnostic_message(diagnostic);
            lv_label_set_text(diag_info_label, message);
            lv_obj_clear_flag(diag_info_label, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

void MenuScreen::update_ble_status() {
    if (!visible || !bluetooth_manager) return;

    bool en = bluetooth_manager->is_enabled();
    bool conn = bluetooth_manager->is_connected();

    // Update toggle state (sub-page + inline hub switch)
    if (en) lv_obj_add_state(ble_toggle, LV_STATE_CHECKED);
    else    lv_obj_clear_state(ble_toggle, LV_STATE_CHECKED);
    if (hub_ble_sw_) {
        if (en) lv_obj_add_state(hub_ble_sw_, LV_STATE_CHECKED);
        else    lv_obj_clear_state(hub_ble_sw_, LV_STATE_CHECKED);
    }
    if (hub_ble_sub_) {
        lv_label_set_text(hub_ble_sub_, en ? (conn ? "Connected" : "Advertising") : "Off");
    }

    // Update status text
    if (bluetooth_manager->is_enabled()) {
        if (bluetooth_manager->is_connected()) {
            lv_label_set_text(ble_status_label, "Connected");
        } else {
            lv_label_set_text(ble_status_label, "Advertising");
        }
        lv_obj_clear_flag(ble_status_label, LV_OBJ_FLAG_HIDDEN);
        
        // Show remaining time
        unsigned long remaining_ms = bluetooth_manager->get_bluetooth_timeout_remaining_ms();
        unsigned long remaining_min = remaining_ms / (60 * 1000);
        char timer_text[64];
        snprintf(timer_text, sizeof(timer_text), "Auto-disable in: %lu min", remaining_min);
        lv_label_set_text(ble_timer_label, timer_text);
        lv_obj_clear_flag(ble_timer_label, LV_OBJ_FLAG_HIDDEN);
    } else {
        // When nothing to display hide the status labels
        lv_obj_add_flag(ble_status_label, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(ble_timer_label, LV_OBJ_FLAG_HIDDEN);
    }
}

void MenuScreen::refresh_statistics(bool show_overlay) {
    if (!visible) return;

    // Define the statistics loading operation
    auto load_statistics_operation = [this]() {
        // Log data
        set_label_text_int(sessions_label, grind_logger.get_total_flash_sessions());
        set_label_text_int(events_label, grind_logger.count_total_events_in_flash());
        set_label_text_int(measurements_label, grind_logger.count_total_measurements_in_flash());

        // Lifetime statistics
        set_label_text_int(stat_total_grinds_label, statistics_manager.get_total_grinds());

        // Shot type breakdown (Single/Double/Custom)
        char shot_text[32];
        snprintf(shot_text, sizeof(shot_text), "%lu / %lu / %lu",
                 statistics_manager.get_single_shots(),
                 statistics_manager.get_double_shots(),
                 statistics_manager.get_custom_shots());
        lv_label_set_text(stat_shots_label, shot_text);

        // Motor runtime (convert seconds to hours:minutes)
        uint64_t runtime_ms = statistics_manager.get_motor_runtime_ms();
        uint32_t runtime_sec = static_cast<uint32_t>(runtime_ms / 1000ULL);
        uint32_t hours = runtime_sec / 3600;
        uint32_t minutes = (runtime_sec % 3600) / 60;
        uint32_t seconds = runtime_sec % 60;
        char runtime_text[32];
        if (runtime_sec >= 3600) {
            snprintf(runtime_text, sizeof(runtime_text), "%luh %lum", hours, minutes);
        } else if (runtime_sec >= 60) {
            snprintf(runtime_text, sizeof(runtime_text), "%lum %lus", minutes, seconds);
        } else if (runtime_ms >= 1000) {
            float seconds_float = static_cast<float>(runtime_ms) / 1000.0f;
            snprintf(runtime_text, sizeof(runtime_text), "%.1fs", seconds_float);
        } else {
            snprintf(runtime_text, sizeof(runtime_text), "%llums", static_cast<unsigned long long>(runtime_ms));
        }
        lv_label_set_text(stat_motor_runtime_label, runtime_text);

        // Device uptime
        char uptime_text[32];
        uint32_t uptime_hours = statistics_manager.get_device_uptime_hrs();
        uint32_t uptime_minutes = statistics_manager.get_device_uptime_min_remainder();
        snprintf(uptime_text, sizeof(uptime_text), "%luh %lum", uptime_hours, uptime_minutes);
        lv_label_set_text(stat_device_uptime_label, uptime_text);

        // Total weight
        char weight_text[32];
        snprintf(weight_text, sizeof(weight_text), "%.2f kg", statistics_manager.get_total_weight_kg());
        lv_label_set_text(stat_total_weight_label, weight_text);

        // Mode grinds (Weight/Time)
        char mode_text[32];
        snprintf(mode_text, sizeof(mode_text), "%lu / %lu",
                 statistics_manager.get_weight_mode_grinds(),
                 statistics_manager.get_time_mode_grinds());
        lv_label_set_text(stat_mode_grinds_label, mode_text);

        // Average accuracy
        char accuracy_text[32];
        snprintf(accuracy_text, sizeof(accuracy_text), "%.2fg", statistics_manager.get_avg_accuracy_g());
        lv_label_set_text(stat_avg_accuracy_label, accuracy_text);

        // Total pulses (also show average)
        char pulses_text[32];
        snprintf(pulses_text, sizeof(pulses_text), "%lu (avg: %.1f)",
                 statistics_manager.get_total_pulses(),
                 statistics_manager.get_avg_pulses());
        lv_label_set_text(stat_total_pulses_label, pulses_text);
    };

    // Used for when we reload the statistics after a data purge
    if (!show_overlay){
        load_statistics_operation();
        return;
    }

    // Show blocking overlay while loading statistics
    auto& overlay = BlockingOperationOverlay::getInstance();
    overlay.show_and_execute(BlockingOperation::LOADING_STATISTICS, load_statistics_operation);
}

void MenuScreen::sync_brightness_normal(int percent) {
    if (brightness_normal_slider) lv_slider_set_value(brightness_normal_slider, percent, LV_ANIM_OFF);
    if (hub_bright_slider_) lv_slider_set_value(hub_bright_slider_, percent, LV_ANIM_OFF);
    update_brightness_labels(percent, -1);
    if (hub_bright_val_) {
        char b[8];
        snprintf(b, sizeof(b), "%d%%", percent);
        lv_label_set_text(hub_bright_val_, b);
    }
}

void MenuScreen::update_brightness_sliders() {
    if (!hardware_manager || !brightness_normal_slider || !brightness_screensaver_slider) return;
    
    // Read from the dedicated "brightness" namespace using a local Preferences
    // instance so we don't interfere with the global shared handle.
    Preferences prefs;
    prefs.begin("brightness", false); // writable so namespace is created on first use
    
    // Load brightness values from preferences (default to compile-time values)
    float normal_brightness = prefs.getFloat("normal", USER_SCREEN_BRIGHTNESS_NORMAL);
    float screensaver_brightness = prefs.getFloat("screensaver", USER_SCREEN_BRIGHTNESS_DIMMED);
    prefs.end();
    
    // Convert from 0.0-1.0 to 15-100 range
    int normal_percent = (int)(normal_brightness * 100);
    int screensaver_percent = (int)(screensaver_brightness * 100);
    
    // Ensure minimum 15%
    if (normal_percent < HW_DISPLAY_MINIMAL_BRIGHTNESS_PERCENT) normal_percent = HW_DISPLAY_MINIMAL_BRIGHTNESS_PERCENT;
    if (screensaver_percent < HW_DISPLAY_MINIMAL_BRIGHTNESS_PERCENT) screensaver_percent = HW_DISPLAY_MINIMAL_BRIGHTNESS_PERCENT;
    
    // Update sliders
    lv_slider_set_value(brightness_normal_slider, normal_percent, LV_ANIM_OFF);
    lv_slider_set_value(brightness_screensaver_slider, screensaver_percent, LV_ANIM_OFF);

    // Inline hub brightness slider + value label
    if (hub_bright_slider_) lv_slider_set_value(hub_bright_slider_, normal_percent, LV_ANIM_OFF);
    if (hub_bright_val_) {
        char b[8];
        snprintf(b, sizeof(b), "%d%%", normal_percent);
        lv_label_set_text(hub_bright_val_, b);
    }

    update_brightness_labels(normal_percent, screensaver_percent);
}

void MenuScreen::update_brightness_labels(int normal_percent, int screensaver_percent) {
    if (brightness_normal_label && normal_percent >= 0) {
        char normal_text[32];
        snprintf(normal_text, sizeof(normal_text), "Brightness: %d%%", normal_percent);
        lv_label_set_text(brightness_normal_label, normal_text);
    }

    if (brightness_screensaver_label && screensaver_percent >= 0) {
        char screensaver_text[32];
        snprintf(screensaver_text, sizeof(screensaver_text), "Dimmed: %d%%", screensaver_percent);
        lv_label_set_text(brightness_screensaver_label, screensaver_text);
    }
}

void MenuScreen::update_grinder_purge_amount_label(float amount_g) {
    if (grinder_purge_amount_label) {
        char buffer[16];
        float clamped_amount = amount_g;
        if (clamped_amount < GRIND_PURGE_AMOUNT_MIN_G) clamped_amount = GRIND_PURGE_AMOUNT_MIN_G;
        if (clamped_amount > GRIND_PURGE_AMOUNT_MAX_G) clamped_amount = GRIND_PURGE_AMOUNT_MAX_G;
        snprintf(buffer, sizeof(buffer), "Amount: %.1fg", clamped_amount);
        lv_label_set_text(grinder_purge_amount_label, buffer);
    }
}

void MenuScreen::update_grind_freshness_hours_label(float hours) {
    if (grind_freshness_hours_label) {
        char buffer[24];
        if (hours < 1.0f) {
            snprintf(buffer, sizeof(buffer), "Freshness: %.1fh", hours);
        } else {
            snprintf(buffer, sizeof(buffer), "Freshness: %.0fh", hours);
        }
        lv_label_set_text(grind_freshness_hours_label, buffer);
    }
}

lv_obj_t* MenuScreen::create_separator(lv_obj_t* parent, const char* text) {
    // Create separator container
    lv_obj_t* separator_container = lv_obj_create(parent);
    lv_obj_set_size(separator_container, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(separator_container, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(separator_container, 0, 0);
    lv_obj_set_layout(separator_container, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(separator_container, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(separator_container, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(separator_container, LV_OBJ_FLAG_SCROLLABLE);

    // Create left line
    lv_obj_t* left_line = lv_obj_create(separator_container);
    lv_obj_set_size(left_line, LV_SIZE_CONTENT, 2);
    lv_obj_set_flex_grow(left_line, 1);
    lv_obj_set_style_bg_color(left_line, lv_color_hex(THEME_COLOR_TEXT_SECONDARY), 0);
    lv_obj_set_style_border_width(left_line, 0, 0);

    if (!text) {
        // If no text, make the line take full width
        return separator_container;
    }

    // Create text label
    lv_obj_t* separator_label = lv_label_create(separator_container);
    lv_label_set_text(separator_label, text);
    lv_obj_set_style_text_font(separator_label, &lv_font_montserrat_24, 0);
    lv_obj_set_style_text_color(separator_label, lv_color_hex(THEME_COLOR_TEXT_SECONDARY), 0);
    lv_obj_set_style_pad_left(separator_label, 10, 0);
    lv_obj_set_style_pad_right(separator_label, 10, 0);

    // Create right line
    lv_obj_t* right_line = lv_obj_create(separator_container);
    lv_obj_set_size(right_line, LV_SIZE_CONTENT, 2);
    lv_obj_set_flex_grow(right_line, 1);
    lv_obj_set_style_bg_color(right_line, lv_color_hex(THEME_COLOR_TEXT_SECONDARY), 0);
    lv_obj_set_style_border_width(right_line, 0, 0);

    return separator_container;
}

void MenuScreen::update_bluetooth_startup_toggle() {
    if (!ble_startup_toggle) return;

    // Read from the "bluetooth" namespace using a local Preferences instance
    Preferences prefs;
    prefs.begin("bluetooth", true); // read-only

    // Load startup value from preferences (default to false)
    bool startup_enabled = prefs.getBool("startup", true);
    prefs.end();

    // Update toggle state
    if (startup_enabled) {
        lv_obj_add_state(ble_startup_toggle, LV_STATE_CHECKED);
    } else {
        lv_obj_clear_state(ble_startup_toggle, LV_STATE_CHECKED);
    }
}

void MenuScreen::update_logging_toggle() {
    if (!logging_toggle) return;

    // Read from the "logging" namespace using a local Preferences instance
    Preferences prefs;
    prefs.begin("logging", true); // read-only

    // Load logging enabled value from preferences (default to false)
    bool logging_enabled = prefs.getBool("enabled", false);
    prefs.end();

    // Update toggle state
    if (logging_enabled) {
        lv_obj_add_state(logging_toggle, LV_STATE_CHECKED);
    } else {
        lv_obj_clear_state(logging_toggle, LV_STATE_CHECKED);
    }
}

lv_obj_t* MenuScreen::create_static_data_label(lv_obj_t* parent, const char* name, const char* value) {
    lv_obj_t* label;
    lv_obj_t* data_label = create_data_label(parent, name, &label);
    lv_label_set_text(label, value);
    return data_label;
}

lv_obj_t* MenuScreen::create_data_label(lv_obj_t* parent, const char* name, lv_obj_t** variable, bool stacked) {
    return ::create_data_label(parent, name, variable, stacked);
}

lv_obj_t* MenuScreen::create_description_label(lv_obj_t* parent, const char* text) {
    // Create container with padding (similar to create_data_label)
    lv_obj_t* container = lv_obj_create(parent);
    lv_obj_set_style_bg_opa(container, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(container, 0, 0);
    lv_obj_set_style_pad_all(container, 0, 0);
    lv_obj_set_style_pad_left(container, 10, 0);
    lv_obj_set_style_pad_right(container, 14, 0);
    lv_obj_set_style_margin_top(container, 12, 0);
    lv_obj_set_style_margin_bottom(container, 12, 0);
    lv_obj_set_size(container, 280, LV_SIZE_CONTENT);
    lv_obj_clear_flag(container, LV_OBJ_FLAG_SCROLLABLE);

    // Create label inside container
    lv_obj_t* label = lv_label_create(container);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(label, &lv_font_montserrat_24, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(THEME_COLOR_TEXT_SECONDARY), 0);
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(label, LV_PCT(100));

    return label;
}

void MenuScreen::reset_scale_display() {
    if (scale_weight_label) {
        lv_label_set_text(scale_weight_label, "0.0g");
    }
}

void MenuScreen::update_scale_weight(float weight) {
    if (!scale_weight_label) {
        return;
    }
    char buffer[24];
    snprintf(buffer, sizeof(buffer), SYS_WEIGHT_DISPLAY_FORMAT, weight);
    lv_label_set_text(scale_weight_label, buffer);
}

void MenuScreen::update_grind_mode_toggles() {
    // Read swipe enabled from "swipe" namespace
    Preferences swipe_prefs;
    swipe_prefs.begin("swipe", true); // read-only
    bool swipe_enabled = swipe_prefs.getBool("enabled", false);
    swipe_prefs.end();

    // Read current grind mode from main grinder preferences using hardware manager
    int mode_index = 0; // Default to Weight (index 0)
    int grinder_purge_mode_index = GRIND_PURGE_MODE_DEFAULT;  // Default to Purge
    float grinder_purge_amount_g = GRIND_PURGE_AMOUNT_DEFAULT_G;  // Default to 1.0g
    if (hardware_manager) {
        Preferences* main_prefs = hardware_manager->get_preferences();
        if (main_prefs) {
            int stored_mode = main_prefs->getInt("grind_mode", static_cast<int>(GrindMode::WEIGHT));
            mode_index = (stored_mode == static_cast<int>(GrindMode::TIME)) ? 1 : 0;
            grinder_purge_mode_index = main_prefs->getInt(GrindController::PREF_KEY_GRINDER_MODE, GRIND_PURGE_MODE_DEFAULT);
            grinder_purge_amount_g = main_prefs->getFloat(GrindController::PREF_KEY_GRINDER_AMOUNT_G, GRIND_PURGE_AMOUNT_DEFAULT_G);
        }
    }

    if (grind_mode_radio_group) {
        radio_button_group_set_selection(grind_mode_radio_group, mode_index);
    }

    if (grind_mode_swipe_toggle) {
        if (swipe_enabled) {
            lv_obj_add_state(grind_mode_swipe_toggle, LV_STATE_CHECKED);
        } else {
            lv_obj_clear_state(grind_mode_swipe_toggle, LV_STATE_CHECKED);
        }
    }

    // Auto actions toggles (defaults disabled)
    Preferences auto_prefs;
    auto_prefs.begin("autogrind", true);
    bool auto_start_enabled = auto_prefs.getBool("auto_start", false);
    bool auto_return_enabled = auto_prefs.getBool("auto_return", false);
    auto_prefs.end();

    if (auto_start_toggle) {
        if (auto_start_enabled) {
            lv_obj_add_state(auto_start_toggle, LV_STATE_CHECKED);
        } else {
            lv_obj_clear_state(auto_start_toggle, LV_STATE_CHECKED);
        }
    }

    if (auto_return_toggle) {
        if (auto_return_enabled) {
            lv_obj_add_state(auto_return_toggle, LV_STATE_CHECKED);
        } else {
            lv_obj_clear_state(auto_return_toggle, LV_STATE_CHECKED);
        }
    }

    // Update grinder purge mode radio group selection
    if (grinder_purge_mode_radio_group) {
        radio_button_group_set_selection(grinder_purge_mode_radio_group, grinder_purge_mode_index);
    }

    grinder_purge_amount_g = std::clamp(grinder_purge_amount_g, GRIND_PURGE_AMOUNT_MIN_G, GRIND_PURGE_AMOUNT_MAX_G);
    const int slider_min_units = static_cast<int>(GRIND_PURGE_AMOUNT_MIN_G * kPurgeSliderScale + 0.5f);
    const int slider_max_units = static_cast<int>(GRIND_PURGE_AMOUNT_MAX_G * kPurgeSliderScale + 0.5f);

    // Update grinder purge amount slider using kPurgeSliderScale (0.1g resolution)
    if (grinder_purge_amount_slider) {
        int slider_value = static_cast<int>(grinder_purge_amount_g * kPurgeSliderScale + 0.5f);
        slider_value = std::clamp(slider_value, slider_min_units, slider_max_units);
        lv_slider_set_value(grinder_purge_amount_slider, slider_value, LV_ANIM_OFF);
    }

    // Update grinder purge amount label
    update_grinder_purge_amount_label(grinder_purge_amount_g);

    // Load and set grind freshness hours
    float freshness_hours = GRIND_FRESHNESS_DEFAULT_HOURS;
    if (hardware_manager) {
        Preferences* main_prefs = hardware_manager->get_preferences();
        if (main_prefs) {
            freshness_hours = main_prefs->getFloat(GrindController::PREF_KEY_GRIND_FRESHNESS_HOURS, GRIND_FRESHNESS_DEFAULT_HOURS);
        }
    }

    // Map hours to slider index (discrete steps: 0.5, 1, 2, 3, 4, 8, 12, 24, 48)
    static const float freshness_steps[] = {0.5f, 1.0f, 2.0f, 3.0f, 4.0f, 8.0f, 12.0f, 24.0f, 48.0f};
    int slider_index = 5; // Default to 8h
    for (int i = 0; i < 9; i++) {
        if (fabsf(freshness_hours - freshness_steps[i]) < 0.1f) {
            slider_index = i;
            break;
        }
    }

    if (grind_freshness_hours_slider) {
        lv_slider_set_value(grind_freshness_hours_slider, slider_index, LV_ANIM_OFF);
    }

    update_grind_freshness_hours_label(freshness_hours);
}
