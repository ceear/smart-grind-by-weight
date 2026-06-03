#pragma once
#include <driver/i2c_master.h>
#include "../config/constants.h"

struct TouchData {
    uint16_t x;
    uint16_t y;
    bool pressed;
};

class TouchDriver {
private:
    TouchData last_touch;
    bool initialized;
    bool disabled;
    
    // Touch activity tracking
    uint32_t last_touch_time;

public:
    void init();
    void update();
    void disable();
    void enable();
    TouchData get_touch_data() const { return last_touch; }
    bool is_pressed() const { return last_touch.pressed; }

    // True if init exhausted all retries without the touch controller responding.
    // Used to surface a diagnostic warning; the device stays usable via web/BLE.
    bool init_failed() const { return init_failed_; }

    // Touch activity timing
    uint32_t get_ms_since_last_touch() const;

private:
    // Bit-bang an I2C bus recovery (clock out a stuck slave + STOP) on the touch pins.
    // Must run while the IDF master driver does NOT own the bus.
    void recover_i2c_bus();
    // Recover + create the master bus + probe the controller (ACK-based). Returns true
    // if the controller responds; on failure the bus is torn down again.
    bool try_bring_up_bus();

    bool init_failed_ = false;

    i2c_master_bus_handle_t bus_handle = nullptr;
    i2c_master_dev_handle_t device_handle = nullptr;
};
