/* Desktop shell: wallpaper, icons, taskbar, start menu, popups, cursor. */
#pragma once
#include "apps.h"
#include "gfx.h"
#include "input.h"

#define TASKBAR_H 40

struct desktop_settings {
    int mouse_speed; /* 1..3 */
    bool clock_24h;
};

/* back and wallpaper are both width*height pixel buffers. */
void desktop_init(uint32_t *back, uint32_t *wallpaper, int width, int height);
void desktop_event(const struct input_event *e);
void desktop_tick(uint64_t ms);
/* Redraw damaged areas and hand each finished rectangle to present(). */
void desktop_compose(void (*present)(struct rect r));

struct window *desktop_open(enum app_id id);
void desktop_notify(const char *message);
void desktop_ask_power(bool restart); /* shows a confirmation dialog */
void desktop_theme_changed(void);
struct desktop_settings *desktop_settings(void);
void desktop_screen_size(int *w, int *h);

/* read-only state used by the tests */
void desktop_pointer(int *x, int *y);
bool desktop_start_open(void);
bool desktop_context_open(void);
bool desktop_dialog_open(void);
