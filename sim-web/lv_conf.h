#pragma once
// LVGL's CMake support looks for lv_conf.h next to the lvgl/ FetchContent
// checkout. Keep the real firmware config (../include/lv_conf.h)
// authoritative and only forward to it here; SMART_GRIND_WEB_SIM selects
// the handful of lines that must differ for a software-rendered, non-ESP32
// build (verified against include/lv_conf.h in this repo, same technique
// the fork's sim/lv_conf.h already proved for its own Windows target).
#include "../include/lv_conf.h"
