/* Settings. Changes apply immediately and are lost at power off. */
#include "desktop.h"
#include "sys.h"
#include "theme.h"

enum row { ROW_THEME, ROW_ACCENT, ROW_MOUSE, ROW_CLOCK, ROW_COUNT };

static const char *const row_names[ROW_COUNT] = {
    "Theme", "Accent", "Mouse speed", "Clock",
};
static const char *const choices[ROW_COUNT][3] = {
    {"Dark", "Light", NULL},
    {"Teal", "Cyan", "Blue"},
    {"1x", "2x", "3x"},
    {"24-hour", "12-hour", NULL},
};

/* Used by both painting and clicking, so they cannot disagree. */
static struct rect choice_rect(int row, int i)
{
    return (struct rect){120 + i * 88, 14 + row * 40, 80, 28};
}

static int current_choice(int row)
{
    switch (row) {
    case ROW_THEME: return theme_is_light();
    case ROW_ACCENT: return theme_accent();
    case ROW_MOUSE: return desktop_settings()->mouse_speed - 1;
    default: return !desktop_settings()->clock_24h;
    }
}

static void apply(int row, int i)
{
    switch (row) {
    case ROW_THEME: theme_set(i == 1, theme_accent()); break;
    case ROW_ACCENT: theme_set(theme_is_light(), i); break;
    case ROW_MOUSE: desktop_settings()->mouse_speed = i + 1; break;
    default: desktop_settings()->clock_24h = i == 0; break;
    }
    klog("[settings] %s = %s", row_names[row], choices[row][i]);
    desktop_theme_changed(); /* everything may look different now */
}

static void settings_click(struct window *w, int x, int y)
{
    (void)w;
    for (int row = 0; row < ROW_COUNT; row++)
        for (int i = 0; i < 3 && choices[row][i]; i++)
            if (rect_contains(choice_rect(row, i), x, y)) {
                apply(row, i);
                return;
            }
}

static void settings_paint(struct window *w, struct surface *s, struct rect c)
{
    (void)w;
    const struct theme *t = theme();
    for (int row = 0; row < ROW_COUNT; row++) {
        gfx_text(s, c.x + 14, c.y + 20 + row * 40, row_names[row], t->text);
        for (int i = 0; i < 3 && choices[row][i]; i++) {
            struct rect r = choice_rect(row, i);
            r.x += c.x;
            r.y += c.y;
            bool on = current_choice(row) == i;
            gfx_round(s, r, 4, on ? t->accent : t->field);
            if (!on)
                gfx_frame(s, r, t->border);
            gfx_text_center(s, r, choices[row][i],
                            on ? t->accent_text : t->text);
        }
    }

    int y = c.y + 14 + ROW_COUNT * 40 + 8;
    gfx_fill(s, (struct rect){c.x + 14, y, c.w - 28, 1}, t->border);
    char line[96];
    int sw, sh;
    desktop_screen_size(&sw, &sh);
    ksnprintf(line, sizeof(line), "Display: %d x %d (set at boot)", sw, sh);
    gfx_text(s, c.x + 14, y + 12, line, t->text);
    struct sys_meminfo m;
    sys_meminfo(&m);
    ksnprintf(line, sizeof(line), "Memory:  %lu MiB", m.phys_total_kb / 1024);
    gfx_text(s, c.x + 14, y + 30, line, t->text);
    gfx_text_n(s, c.x + 14, y + 48, sys_cpu_name(), (c.w - 28) / CHAR_W,
               t->text_dim);
    gfx_text(s, c.x + 14, y + 72, "Settings are not saved yet.", t->text_dim);
}

const struct app_info app_settings = {
    .name = "Settings",
    .w = 400, .h = 300, .min_w = 400, .min_h = 300,
    .ops = {.paint = settings_paint, .click = settings_click},
};
