#pragma once
#include <lvgl.h>
#include "../../config/constants.h"
#include "../../bluetooth/manager.h"
#include "../../controllers/grind_controller.h"
#include "../../system/diagnostics_controller.h"
#include "../ui_helpers.h"

class GrindingScreen;  // Forward declaration

class MenuScreen {
private:
    lv_obj_t* screen;
    lv_obj_t* menu;
    lv_obj_t* info_page;
    lv_obj_t* bluetooth_page;
    lv_obj_t* wifi_page;
    lv_obj_t* display_page;
    lv_obj_t* grind_mode_page;        // Grind category list (nav -> the 3 sub-pages)
    lv_obj_t* grind_mode_sub_page;    // Mode (Weight/Time + swipe)
    lv_obj_t* grind_automation_page;  // Automation (start/return)
    lv_obj_t* grind_purging_page;     // Purging (mode + amount + freshness)
    lv_obj_t* data_page;
    lv_obj_t* stats_page;
    lv_obj_t* diagnostics_page;
    lv_obj_t* scale_page;

    // Info tab elements
    lv_obj_t* info_label;
    lv_obj_t* uptime_label;
    lv_obj_t* memory_label;
    lv_obj_t* instant_label;
    lv_obj_t* samples_label;
    lv_obj_t* raw_label;
    lv_obj_t* sessions_label;
    lv_obj_t* events_label;
    lv_obj_t* measurements_label;
    lv_obj_t* refresh_stats_button;

    // Lifetime statistics labels
    lv_obj_t* stat_total_grinds_label;
    lv_obj_t* stat_shots_label;
    lv_obj_t* stat_motor_runtime_label;
    lv_obj_t* stat_device_uptime_label;
    lv_obj_t* stat_total_weight_label;
    lv_obj_t* stat_mode_grinds_label;
    lv_obj_t* stat_avg_accuracy_label;
    lv_obj_t* stat_total_pulses_label;
    
    // Menu toggle elements
    lv_obj_t* ble_toggle;
    lv_obj_t* ble_startup_toggle;
    lv_obj_t* ble_status_label;
    lv_obj_t* ble_timer_label;
    lv_obj_t* logging_toggle;

    // WiFi page elements
    lv_obj_t* wifi_enable_toggle;
    lv_obj_t* wifi_startup_toggle;
    lv_obj_t* wifi_status_label;
    lv_obj_t* wifi_ssid_label;
    lv_obj_t* wifi_ip_label;
    lv_obj_t* wifi_setup_button;
    lv_obj_t* wifi_forget_button;

    lv_obj_t* brightness_normal_slider;
    lv_obj_t* brightness_screensaver_slider;
    lv_obj_t* brightness_normal_label;
    lv_obj_t* brightness_screensaver_label;
    lv_obj_t* purge_button;
    lv_obj_t* reset_button;
    
    // Grind mode tab elements
    lv_obj_t* grind_mode_radio_group;
    lv_obj_t* grind_mode_swipe_toggle;
    lv_obj_t* auto_start_toggle;
    lv_obj_t* auto_return_toggle;
    lv_obj_t* grinder_purge_mode_radio_group;
    lv_obj_t* grinder_purge_amount_slider;
    lv_obj_t* grinder_purge_amount_label;
    lv_obj_t* grind_freshness_hours_slider;
    lv_obj_t* grind_freshness_hours_label;

    // Tools entries / scale page elements
    lv_obj_t* scale_item;
    lv_obj_t* cal_button;
    lv_obj_t* motor_test_button;
    lv_obj_t* autotune_button;
    lv_obj_t* scale_weight_label;
    lv_obj_t* scale_tare_button;

    // Diagnostics tab elements
    lv_obj_t* diag_status_label;
    lv_obj_t* diag_calibration_factor_label;
    lv_obj_t* diag_std_dev_g_label;
    lv_obj_t* diag_std_dev_adc_label;
    lv_obj_t* diag_noise_level_label;
    lv_obj_t* diag_motor_latency_label;
    lv_obj_t* diag_info_label;
    lv_obj_t* diag_reset_button;

    // Segmented-hub (settings menu redesign) elements
    int active_tab_;
    lv_obj_t* segment_;
    lv_obj_t* list_tools_;
    lv_obj_t* list_settings_;
    lv_obj_t* list_system_;
    lv_obj_t* hub_ble_sw_;       // inline Bluetooth toggle (Settings tab)
    lv_obj_t* hub_wifi_sw_;      // inline WiFi toggle
    lv_obj_t* hub_ble_sub_;      // Bluetooth row sub-label (status text)
    lv_obj_t* hub_wifi_sub_;     // WiFi row sub-label
    lv_obj_t* hub_bright_slider_; // inline brightness slider
    lv_obj_t* hub_bright_val_;   // brightness value label
    lv_obj_t* hub_diag_dot_;     // Diagnostics status dot (System tab)

    // Common elements
    bool visible;
    bool scale_active;
    
    BluetoothManager* bluetooth_manager;
    GrindController* grind_controller;
    GrindingScreen* grinding_screen;
    class HardwareManager* hardware_manager; // Forward declaration to access preferences
    DiagnosticsController* diagnostics_controller;

public:
    static constexpr float kPurgeSliderScale = 10.0f; // Slider uses 0.1g increments

    void create(BluetoothManager* bluetooth, GrindController* grind_ctrl, GrindingScreen* grind_screen, class HardwareManager* hw_mgr, DiagnosticsController* diag_ctrl);
    void show();
    void hide();
    void update_info(const WeightSensor* weight_sensor, unsigned long uptime_ms, size_t free_heap);
    void update_diagnostics(WeightSensor* weight_sensor);
    void update_ble_status();
    void refresh_statistics(bool show_overlay = true);
    void update_brightness_labels(int normal_percent = -1, int screensaver_percent = -1); // Use negative value to leave unchanged
    void update_brightness_sliders();
    void sync_brightness_normal(int percent); // Keep sub-page + inline hub slider/labels in sync
    void update_bluetooth_startup_toggle();
    void update_logging_toggle();
    void update_wifi_status();
    void update_grind_mode_toggles();
    void update_grinder_purge_amount_label(float amount_g);
    void update_grind_freshness_hours_label(float hours);
    void reset_scale_display();
    void update_scale_weight(float weight);

    bool is_visible() const { return visible; }
    lv_obj_t* get_screen() const { return screen; }
    lv_obj_t* get_tabview() const { return menu; }
    lv_obj_t* get_diagnostics_page() const { return diagnostics_page; }
    lv_obj_t* get_cal_button() const { return cal_button; }
    lv_obj_t* get_purge_button() const { return purge_button; }
    lv_obj_t* get_reset_button() const { return reset_button; }
    lv_obj_t* get_motor_test_button() const { return motor_test_button; }
    lv_obj_t* get_autotune_button() const { return autotune_button; }
    bool is_scale_page_active() const { return scale_active; }
    lv_obj_t* get_ble_toggle() const { return ble_toggle; }
    lv_obj_t* get_ble_startup_toggle() const { return ble_startup_toggle; }
    lv_obj_t* get_wifi_enable_toggle() const { return wifi_enable_toggle; }
    lv_obj_t* get_wifi_startup_toggle() const { return wifi_startup_toggle; }
    lv_obj_t* get_logging_toggle() const { return logging_toggle; }
    lv_obj_t* get_refresh_stats_button() const { return refresh_stats_button; }
    lv_obj_t* get_diag_reset_button() const { return diag_reset_button; }
    lv_obj_t* get_brightness_normal_slider() const { return brightness_normal_slider; }
    lv_obj_t* get_brightness_screensaver_slider() const { return brightness_screensaver_slider; }
    lv_obj_t* get_grind_mode_radio_group() const { return grind_mode_radio_group; }
    lv_obj_t* get_grind_mode_swipe_toggle() const { return grind_mode_swipe_toggle; }
    lv_obj_t* get_auto_start_toggle() const { return auto_start_toggle; }
    lv_obj_t* get_auto_return_toggle() const { return auto_return_toggle; }
    lv_obj_t* get_grinder_purge_mode_radio_group() const { return grinder_purge_mode_radio_group; }
    lv_obj_t* get_grinder_purge_amount_slider() const { return grinder_purge_amount_slider; }
    lv_obj_t* get_grind_freshness_hours_slider() const { return grind_freshness_hours_slider; }

    // Segmented-hub inline controls (source-agnostic handlers read the firing widget)
    lv_obj_t* get_hub_ble_switch() const { return hub_ble_sw_; }
    lv_obj_t* get_hub_wifi_switch() const { return hub_wifi_sw_; }
    lv_obj_t* get_hub_brightness_slider() const { return hub_bright_slider_; }
    int get_active_tab() const { return active_tab_; }

private:
    enum HubRowKind { HUB_NAV, HUB_TOGGLE, HUB_SLIDER };
    // Build one 56px hub row: [icon][body: label + optional sub][trailing control].
    // out_control returns the switch (TOGGLE) / slider (SLIDER); NAV adds a chevron.
    lv_obj_t* create_hub_row(lv_obj_t* list, const lv_image_dsc_t* icon,
                             const char* label, const char* sub, HubRowKind kind,
                             lv_obj_t** out_control, lv_obj_t** out_sub_label = nullptr);
    // Flat settings kit (matches the hub-row design language: flat on black,
    // hairline bottom dividers, montserrat_28). Used by the detail sub-pages.
    lv_obj_t* create_section_header(lv_obj_t* parent, const char* text);
    lv_obj_t* create_flat_toggle_row(lv_obj_t* parent, const char* text, lv_obj_t** out_toggle);
    lv_obj_t* create_flat_slider_row(lv_obj_t* parent, const char* text,
                                     lv_obj_t** out_label, lv_obj_t** out_slider,
                                     lv_color_t color = lv_color_hex(THEME_COLOR_ACCENT),
                                     uint32_t min = 0, uint32_t max = 100);
    lv_obj_t* create_flat_action_button(lv_obj_t* parent, const char* text, lv_color_t color);
    void create_menu_ui();
    void create_info_page(lv_obj_t* parent);
    void create_bluetooth_page(lv_obj_t* parent);
    void create_wifi_page(lv_obj_t* parent);
    void create_display_page(lv_obj_t* parent);
    void create_grind_mode_page(lv_obj_t* parent);
    void create_grind_mode_sub_page(lv_obj_t* parent);
    void create_grind_automation_page(lv_obj_t* parent);
    void create_grind_purging_page(lv_obj_t* parent);
    void create_scale_page(lv_obj_t* parent);
    void create_data_page(lv_obj_t* parent);
    void create_stats_page(lv_obj_t* parent);
    void create_diagnostics_page(lv_obj_t* parent);
    lv_obj_t* create_separator(lv_obj_t* parent, const char* text = nullptr);
    lv_obj_t *create_static_data_label(lv_obj_t *parent, const char *name,
                                       const char *value);
    lv_obj_t *create_data_label(lv_obj_t *parent, const char *name,
                                lv_obj_t **variable, bool stacked = false);
    lv_obj_t *create_description_label(lv_obj_t *parent, const char *text);
};
