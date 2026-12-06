#pragma once
#include "klib.h"

struct theme {
    uint32_t wall_top, wall_bottom;
    uint32_t panel, panel_hi, window, field;
    uint32_t text, text_dim;
    uint32_t title_active, title_inactive, border;
    uint32_t accent, accent_text;
};

#define ACCENT_COUNT 3
extern const char *const accent_names[ACCENT_COUNT];

const struct theme *theme(void);
void theme_set(bool light, int accent);
bool theme_is_light(void);
int theme_accent(void);
