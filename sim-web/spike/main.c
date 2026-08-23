// sim-web/spike/main.c
#include "lvgl.h"
#include <emscripten.h>
#include <stdio.h>

static lv_display_t *display;

void frame(void) {
    lv_timer_handler();
}

int main(void) {
    lv_init();
    display = lv_sdl_window_create(280, 456);
    if (!display) {
        printf("lv_sdl_window_create failed\n");
        return 1;
    }
    lv_sdl_window_set_title(display, "LVGL Emscripten spike");
    lv_indev_t *mouse = lv_sdl_mouse_create();
    (void)mouse;

    lv_obj_t *box = lv_obj_create(lv_screen_active());
    lv_obj_set_size(box, 120, 120);
    lv_obj_center(box);
    lv_obj_set_style_bg_color(box, lv_color_hex(0xFF3D00), 0);

    lv_obj_t *label = lv_label_create(lv_screen_active());
    lv_label_set_text(label, "LVGL in the browser");
    lv_obj_align(label, LV_ALIGN_BOTTOM_MID, 0, -20);

    emscripten_set_main_loop(frame, 0, 1);
    return 0;
}
