cmake_minimum_required(VERSION 3.24)
project(smart_grind_web_sim LANGUAGES C CXX)

include(FetchContent)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)

get_filename_component(PROJECT_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)

# LVGL's own CMake target (built via FetchContent below) needs -sUSE_SDL=2 on
# its compile step too -- target_compile_options() on our own executable only
# affects our own translation units, not the lvgl library's. Setting it
# globally here (before FetchContent_MakeAvailable) covers both, same as
# sim-web/spike/CMakeLists.txt already proved.
add_compile_options("-sUSE_SDL=2")

FetchContent_Declare(
    lvgl
    GIT_REPOSITORY https://github.com/lvgl/lvgl.git
    GIT_TAG v9.5.0
    GIT_SHALLOW TRUE
)
set(CONFIG_LV_BUILD_DEMOS OFF CACHE BOOL "" FORCE)
set(CONFIG_LV_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CONFIG_LV_USE_THORVG_INTERNAL OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(lvgl)

target_compile_definitions(lvgl PUBLIC SMART_GRIND_WEB_SIM)
target_include_directories(lvgl PUBLIC "${CMAKE_CURRENT_LIST_DIR}")

add_executable(smart-grind-web-sim
    main.cpp
    "${PROJECT_ROOT}/src/ui/ui_helpers.cpp"
    "${PROJECT_ROOT}/src/ui/screens/ready_screen.cpp"
    "${PROJECT_ROOT}/src/ui/screens/grinding_screen_arc.cpp"
    "${PROJECT_ROOT}/src/ui/screens/grinding_screen_chart.cpp"
    "${PROJECT_ROOT}/src/font/lv_font_montserrat_56.c"
    "${PROJECT_ROOT}/src/font/lv_font_montserrat_60.c"
    # ready_screen.cpp calls format_ready_value(), which lives in
    # grind_mode_traits.cpp -- a transitive dependency, not a "screen" file,
    # but required to link. See platform/Preferences.h for why this compiles
    # without a real ESP32 NVS library.
    "${PROJECT_ROOT}/src/controllers/grind_mode_traits.cpp"
)

target_compile_definitions(smart-grind-web-sim PRIVATE SMART_GRIND_WEB_SIM)
target_include_directories(smart-grind-web-sim PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/platform"
    "${PROJECT_ROOT}/src"
    "${PROJECT_ROOT}/include"
    "${lvgl_SOURCE_DIR}/src"
)
target_link_libraries(smart-grind-web-sim PRIVATE lvgl)

target_link_options(smart-grind-web-sim PRIVATE
    "-sUSE_SDL=2"
    "-sASYNCIFY"
    "-sALLOW_MEMORY_GROWTH=1"
    "--shell-file=${CMAKE_CURRENT_LIST_DIR}/shell.html"
)
set_target_properties(smart-grind-web-sim PROPERTIES SUFFIX ".html")
