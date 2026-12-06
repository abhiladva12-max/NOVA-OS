/* Built-in applications. They are linked into the kernel (no processes yet). */
#pragma once
#include "wm.h"

enum app_id {
    APP_TERMINAL,
    APP_MONITOR,
    APP_CALCULATOR,
    APP_SETTINGS,
    APP_ABOUT,
    APP_COUNT
};

struct app_info {
    const char *name;
    int w, h, min_w, min_h;
    size_t state_size;
    struct app_ops ops;
};

extern const struct app_info app_terminal, app_monitor, app_calculator,
    app_settings, app_about;
extern const struct app_info *const app_table[APP_COUNT];

/* read-only views used by the tests */
int terminal_line_count(const struct window *w);
const char *terminal_line(const struct window *w, int index);
const char *calculator_display(const struct window *w);
