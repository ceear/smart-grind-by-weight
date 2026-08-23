// Minimal stub to prove the real screen sources compile and link for wasm.
// Replaced in full by Task 3's real harness.
#include <lvgl.h>
#include <emscripten.h>
#include "ui/screens/ready_screen.h"
#include "ui/screens/grinding_screen_arc.h"
#include "ui/screens/grinding_screen_chart.h"

static ReadyScreen ready_screen;
static GrindingScreenArc arc_screen;
static GrindingScreenChart chart_screen;

static void frame() { lv_timer_handler(); }

int main() {
    lv_init();
    lv_display_t* display = lv_sdl_window_create(280, 456);
    lv_sdl_window_set_title(display, "Smart Grind - screen compile check");
    lv_sdl_mouse_create();

    ready_screen.create();
    arc_screen.create();
    chart_screen.create();
    ready_screen.show();

    emscripten_set_main_loop(frame, 0, 1);
    return 0;
}
