/* Window manager: z-order, focus, move/resize/minimise/maximise, dispatch. */
#pragma once
#include "gfx.h"
#include "input.h"

#define WM_MAX_WINDOWS 10
#define WM_TITLE_H 28
#define WM_BUTTON_W 34
#define WM_GRIP 6
#define WM_SHADOW 6

struct window;

/* All callbacks are optional except paint. */
struct app_ops {
    void (*paint)(struct window *w, struct surface *s, struct rect content);
    void (*key)(struct window *w, const struct input_event *e);
    void (*click)(struct window *w, int x, int y); /* content coordinates */
    void (*scroll)(struct window *w, int delta);
    bool (*tick)(struct window *w, uint64_t ms); /* true = repaint */
};

struct window {
    bool used, minimized, maximized;
    char title[32];
    struct rect frame, saved; /* saved = frame before maximising */
    int min_w, min_h;
    const struct app_ops *ops;
    void *state; /* released with sys_free() when the window closes */
};

void wm_init(int screen_w, int work_h); /* work_h excludes the taskbar */
struct window *wm_open(const char *title, int w, int h, int min_w, int min_h,
                       const struct app_ops *ops, void *state);
void wm_close(struct window *w);
void wm_focus(struct window *w); /* raise; restores a minimised window */
void wm_minimize(struct window *w);
void wm_toggle_maximize(struct window *w);
void wm_cycle(void); /* Alt+Tab */

struct window *wm_focused(void);
struct window *wm_slot(int i); /* stable order for the taskbar; may be NULL */
struct window *wm_at(int x, int y);
struct rect wm_content(const struct window *w);
void wm_invalidate(struct window *w);
unsigned wm_generation(void); /* changes when the window list or focus does */

bool wm_pointer_down(int x, int y, uint64_t ms); /* false = no window there */
void wm_pointer_move(int x, int y);
void wm_pointer_up(int x, int y);
bool wm_captured(void); /* a button is held on a window */
void wm_wheel(int x, int y, int delta);
void wm_key(const struct input_event *e);
void wm_tick(uint64_t ms);
void wm_paint(struct surface *s);
