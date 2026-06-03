#pragma once

//==============================================================================
// HARDWARE CONFIGURATION CONSTANTS
//==============================================================================
// This file contains hardware-specific configuration values that define the
// physical characteristics and constraints of the ESP32-S3 coffee grinder system.
// These values are tied to the specific hardware implementation and should only
// be modified when changing hardware components.

//------------------------------------------------------------------------------
// GPIO PIN ASSIGNMENTS
//------------------------------------------------------------------------------
// Touch Controller (I2C)
#define HW_TOUCH_I2C_SDA_PIN 47                                                // I2C data pin for capacitive touch controller
#define HW_TOUCH_I2C_SCL_PIN 48                                                // I2C clock pin for capacitive touch controller
#define HW_TOUCH_I2C_ADDRESS 0x38                                              // I2C address of FT3168 touch controller

// Touch init robustness: a warm reboot can leave the touch chip mid-I2C-transaction,
// holding SDA low (stuck bus) -> touch dead until another reboot. At init we run a
// bit-bang bus recovery and probe the chip; if it doesn't respond we retry briefly.
#define HW_TOUCH_RECOVERY_CLOCK_PULSES 10                                      // SCL pulses to free a stuck slave
#define HW_TOUCH_RECOVERY_HALF_PERIOD_US 5                                     // ~100 kHz during recovery clocking
#define HW_TOUCH_PROBE_TIMEOUT_MS 50                                          // i2c_master_probe timeout per attempt
#define HW_TOUCH_INIT_RETRY_WINDOW_MS 2000                                     // Keep retrying init for up to this long
#define HW_TOUCH_INIT_RETRY_INTERVAL_MS 500                                    // Delay between init retry attempts

// Display Controller (QSPI)
#define HW_DISPLAY_CS_PIN 9                                                    // SPI chip select for display controller
#define HW_DISPLAY_SCK_PIN 10                                                  // SPI clock for display controller
#define HW_DISPLAY_D0_PIN 11                                                   // SPI data line 0 (QSPI mode)
#define HW_DISPLAY_D1_PIN 12                                                   // SPI data line 1 (QSPI mode)
#define HW_DISPLAY_D2_PIN 13                                                   // SPI data line 2 (QSPI mode)
#define HW_DISPLAY_D3_PIN 14                                                   // SPI data line 3 (QSPI mode)
#define HW_DISPLAY_RESET_PIN 21                                                // Display reset pin

// Load Cell ADC Pins
#define HW_LOADCELL_DOUT_PIN 3                                                 // HX711 data output pin
#define HW_LOADCELL_SCK_PIN 2                                                  // HX711 serial clock pin

// Motor Control
#define HW_MOTOR_RELAY_PIN 18                                                  // GPIO pin for grinder motor control relay
#define HW_GRINDER_SETTLING_TIME_MS 500                                        // Startup transient immunity (tune based on mechanical rigidity, 0 to disable)

//------------------------------------------------------------------------------
// LOAD CELL ADC SPECIFICATIONS
//------------------------------------------------------------------------------
// Sample rate configuration
#define HW_LOADCELL_SAMPLE_RATE_SPS 10                                         // Current sample rate setting
#define HW_LOADCELL_SAMPLE_INTERVAL_MS (1000 / HW_LOADCELL_SAMPLE_RATE_SPS)   // Calculated sample interval

// Calibration validation
#define HW_LOADCELL_CAL_MIN_ADC_VALUE 1000                                    // Minimum ADC value to confirm weight placed on scale

//------------------------------------------------------------------------------
// DISPLAY SPECIFICATIONS  
//------------------------------------------------------------------------------
#define HW_DISPLAY_WIDTH_PX 280                                                // LCD width in pixels
#define HW_DISPLAY_HEIGHT_PX 456                                               // LCD height in pixels
#define HW_DISPLAY_OFFSET_X_PX 0                                               // X offset for display positioning
#define HW_DISPLAY_ROTATION_DEG 0                                              // Display rotation angle
#define HW_DISPLAY_IPS_INVERT_X 180                                            // IPS X-axis inversion setting
#define HW_DISPLAY_IPS_INVERT_Y 24                                             // IPS Y-axis inversion setting
#define HW_DISPLAY_COLOR_ORDER 20                                              // Color channel ordering
#define HW_DISPLAY_MINIMAL_BRIGHTNESS_PERCENT 15                               // Minimum brightness percentage (to avoid too dim to see)

// QSPI bus clock for the AMOLED panel. The GFX library defaults to 40 MHz; the
// CO5300 panel on this board runs at 80 MHz, which halves the full-screen transfer
// time (~12 ms -> ~6 ms) and removes the stutter when swiping between mode screens.
// If you see display artifacts/flicker, step down to 60-72 MHz.
#define HW_DISPLAY_QSPI_SPEED_HZ 80000000

// LVGL draw buffer height in rows (allocated in PSRAM). A full-screen buffer lets a
// full-screen redraw (horizontal swipe) render in a single pass instead of ~12 partial
// slices, reducing per-frame overhead and frame-time jitter.
#define HW_DISPLAY_DRAW_BUFFER_ROWS HW_DISPLAY_HEIGHT_PX
// Internal DMA staging buffer height (rows). DMA-capable internal RAM; kept modest to
// preserve internal RAM for WiFi/BLE. Auto-halves if allocation fails.
#define HW_DISPLAY_DMA_STAGING_ROWS 32

//------------------------------------------------------------------------------
// SERIAL COMMUNICATION
//------------------------------------------------------------------------------
#define HW_SERIAL_BAUD_RATE 115200                                             // UART baud rate for debug/logging output
