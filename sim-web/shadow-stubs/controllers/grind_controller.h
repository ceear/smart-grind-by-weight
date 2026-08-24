#pragma once
// Stand-in for src/controllers/grind_controller.h - the real header pulls
// in LittleFS, FreeRTOS, and real WeightSensor/Grinder value types.
// menu_screen.cpp only calls get_motor_response_latency() on the pointer.
class GrindController {
public:
    float get_motor_response_latency() const { return 62.0f; }

    // menu_screen.cpp reads/writes grinder purge preferences through these
    // key names (GrindController::PREF_KEY_*) via HardwareManager's shared
    // Preferences handle. Values copied verbatim from the real header.
    static constexpr const char* PREF_KEY_GRINDER_MODE = "grinder_mode";
    static constexpr const char* PREF_KEY_GRINDER_AMOUNT_G = "grinder_amt_g";
    static constexpr const char* PREF_KEY_GRIND_FRESHNESS_HOURS = "freshness_hrs";
};
