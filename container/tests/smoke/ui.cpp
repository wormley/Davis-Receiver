/* Smoke test: C++17 + libstdc++ + LVGL linked into an RP2350 binary. */
#include <new>
#include <cstdio>

#include "pico/stdlib.h"
#include "lvgl.h"

static_assert(__cplusplus >= 201703L, "C++17 required");

struct Counter {
    int value;
    explicit Counter(int v) : value(v) {}
    int bump() { return ++value; }
};

int main(void) {
    stdio_init_all();
    printf("LVGL %d.%d.%d\n", lv_version_major(), lv_version_minor(), lv_version_patch());

    /* libstdc++ heap / ctors check */
    Counter* c = new Counter(41);
    printf("counter=%d\n", c->bump());
    delete c;

    lv_init();
    lv_display_create(320, 240);
    lv_obj_t* label = lv_label_create(lv_screen_active());
    lv_label_set_text(label, "rp2350-build smoke");

    while (true) {
        lv_timer_handler();
        sleep_ms(5);
    }
}
