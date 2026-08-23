# sim-web/spike/CMakeLists.txt
cmake_minimum_required(VERSION 3.24)
project(smart_grind_web_sim_spike LANGUAGES C)

include(FetchContent)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# LVGL's own CMake target (built via FetchContent below) needs -sUSE_SDL=2 on
# its compile step too -- target_compile_options() on our "spike" executable
# only affects main.c, not the lvgl library's own translation units. Setting
# it globally here (before FetchContent_MakeAvailable) covers both.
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

target_include_directories(lvgl PUBLIC "${CMAKE_CURRENT_LIST_DIR}")

add_executable(spike main.c)
target_link_libraries(spike PRIVATE lvgl)

target_link_options(spike PRIVATE
    "-sUSE_SDL=2"
    "-sASYNCIFY"
    "-sALLOW_MEMORY_GROWTH=1"
    "--shell-file=${CMAKE_CURRENT_LIST_DIR}/shell.html"
)
set_target_properties(spike PROPERTIES SUFFIX ".html")
