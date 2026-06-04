#include "status_indicator_controller.h"

#include "../../config/constants.h"
#include "../../system/diagnostics_controller.h"
#include "../../network/wifi_manager.h"
#include "../ui_manager.h"

StatusIndicatorController::StatusIndicatorController(UIManager* manager)
    : ui_manager_(manager) {}

void StatusIndicatorController::build() {
    if (!ui_manager_) {
        return;
    }

    if (container_) {
        return;
    }

    // Right-aligned flex row: hidden icons drop out of the flow so the rest reflow
    // and the group stays flush-right (no gaps when an icon is missing).
    container_ = lv_obj_create(lv_scr_act());
    lv_obj_remove_style_all(container_);
    lv_obj_set_size(container_, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_align(container_, LV_ALIGN_TOP_RIGHT, -10, 8);
    lv_obj_set_layout(container_, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(container_, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(container_, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(container_, 10, 0);
    lv_obj_set_style_bg_opa(container_, LV_OPA_TRANSP, 0);
    lv_obj_clear_flag(container_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(container_, LV_OBJ_FLAG_CLICKABLE);

    auto make_icon = [&](const char* sym, uint32_t color) {
        lv_obj_t* ic = lv_label_create(container_);
        lv_label_set_text(ic, sym);
        lv_obj_set_style_text_font(ic, &lv_font_montserrat_24, 0);
        lv_obj_set_style_text_color(ic, lv_color_hex(color), 0);
        lv_obj_add_flag(ic, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(ic, LV_OBJ_FLAG_CLICKABLE);
        return ic;
    };
    // Visual order left -> right: warning, wifi, bluetooth (bluetooth flush right).
    warning_icon_ = make_icon(LV_SYMBOL_WARNING, THEME_COLOR_WARNING);
    wifi_status_icon_ = make_icon(LV_SYMBOL_WIFI, THEME_COLOR_SUCCESS);
    ble_status_icon_ = make_icon(LV_SYMBOL_BLUETOOTH, THEME_COLOR_ACCENT);

    update();
}

void StatusIndicatorController::update() {
    update_ble_status_icon();
    update_wifi_status_icon();
    update_warning_icon();
}

void StatusIndicatorController::update_wifi_status_icon() {
    if (!wifi_status_icon_) {
        return;
    }
    // Green when connected as a station, orange in setup-AP mode, hidden otherwise
    // (off / connecting / disconnected).
    if (wifi_manager.is_connected()) {
        lv_obj_set_style_text_color(wifi_status_icon_, lv_color_hex(THEME_COLOR_SUCCESS), 0);
        lv_obj_clear_flag(wifi_status_icon_, LV_OBJ_FLAG_HIDDEN);
    } else if (wifi_manager.is_setup_ap()) {
        lv_obj_set_style_text_color(wifi_status_icon_, lv_color_hex(THEME_COLOR_WARNING), 0);
        lv_obj_clear_flag(wifi_status_icon_, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(wifi_status_icon_, LV_OBJ_FLAG_HIDDEN);
    }
}

void StatusIndicatorController::update_ble_status_icon() {
    if (!ui_manager_ || !ble_status_icon_) {
        return;
    }

    auto* bluetooth = ui_manager_->bluetooth_manager;
    if (bluetooth && bluetooth->is_enabled()) {
        lv_obj_clear_flag(ble_status_icon_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_text_color(ble_status_icon_,
                                    bluetooth->is_connected() ? lv_color_hex(THEME_COLOR_SUCCESS)
                                                              : lv_color_hex(THEME_COLOR_ACCENT),
                                    0);
    } else {
        lv_obj_add_flag(ble_status_icon_, LV_OBJ_FLAG_HIDDEN);
    }
}

void StatusIndicatorController::update_warning_icon() {
    if (!ui_manager_ || !warning_icon_) {
        return;
    }

    // Check if there are any diagnostic warnings
    if (ui_manager_->diagnostics_controller_) {
        DiagnosticCode diagnostic = ui_manager_->diagnostics_controller_->get_highest_priority_warning();
        if (diagnostic != DiagnosticCode::NONE) {
            lv_obj_clear_flag(warning_icon_, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(warning_icon_, LV_OBJ_FLAG_HIDDEN);
        }
    } else {
        lv_obj_add_flag(warning_icon_, LV_OBJ_FLAG_HIDDEN);
    }
}
