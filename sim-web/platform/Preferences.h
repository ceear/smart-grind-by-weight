#pragma once

// ready_screen.cpp calls format_ready_value(), declared in
// controllers/grind_mode_traits.h and defined in grind_mode_traits.cpp.
// That translation unit also defines a few ProfileController-facing helper
// functions (not called by anything this sim builds, but still compiled as
// part of the same .cpp) which pull in controllers/profile_controller.h,
// which in turn does `#include <Preferences.h>` for the ESP32 Arduino NVS
// library. profile_controller.h only ever stores a `Preferences*` as an
// opaque member and never dereferences it, so a forward declaration is
// enough to compile — no NVS behavior is exercised by the screens this sim
// renders.
class Preferences;
