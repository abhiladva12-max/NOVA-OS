#include "wm.h"
#include "compositor.h"
#include "sys.h"
#include "theme.h"

#define EDGE_LEFT 1
#define EDGE_RIGHT 2
#define EDGE_BOTTOM 4
#define DOUBLE_CLICK_MS 450

enum button { BTN_NONE, BTN_MIN, BTN_MAX, BTN_CLOSE };
enum drag_kind { DRAG_NONE, DRAG_MOVE, DRAG_RESIZE, DRAG_BUTTON, DRAG_CONTENT };

static struct window windows[WM_MAX_WINDOWS];
static int order[WM_MAX_WINDOWS]; /* slot numbers, bottom first */
static int count, opened;
static int screen_w, work_h;
static unsigned generation;

static struct {
    enum drag_kind kind;
    struct window *win;
    int x, y; /* pointer position when the button went down */
    struct rect start;
    int edges;
    enum button button;
    bool moved;
} drag;

static struct {
    struct window *win;
    uint64_t ms;
    int x, y;
} last_title;

static int iabs(int v) { return v < 0 ? -v : v; }
static int imax(int a, int b) { return a > b ? a : b; }
static int imin(int a, int b) { return a < b ? a : b; }

static void damage_window(const struct window *w)
{
    damage_add(rect_grow(w->frame, WM_SHADOW));
}

static void changed(void)
{
    generation++;
    /* title bar colours depend on focus */
    for (int i = 0; i < WM_MAX_WINDOWS; i++)
        if (windows[i].used && !windows[i].minimized)
            damage_window(&windows[i]);
}

void wm_init(int sw, int wh)
{
    memset(windows, 0, sizeof(windows));
    memset(&drag, 0, sizeof(drag));
    memset(&last_title, 0, sizeof(last_title));
    count = opened = 0;
    screen_w = sw;
    work_h = wh;
    generation = 0;
}

static void z_remove(int slot)
{
    int out = 0;
    for (int i = 0; i < count; i++)
        if (order[i] != slot)
            order[out++] = order[i];
    count = out;
}

static void z_top(int slot)
{
    z_remove(slot);
    order[count++] = slot;
}

static void z_bottom(int slot)
{
    z_remove(slot);
    for (int i = count; i > 0; i--)
        order[i] = order[i - 1];
    order[0] = slot;
    count++;
}

struct window *wm_focused(void)
{
    for (int i = count - 1; i >= 0; i--)
        if (!windows[order[i]].minimized)
            return &windows[order[i]];
    return NULL;
}

struct window *wm_slot(int i)
{
    return (i >= 0 && i < WM_MAX_WINDOWS && windows[i].used) ? &windows[i]
                                                              : NULL;
}

unsigned wm_generation(void) { return generation; }

struct window *wm_open(const char *title, int w, int h, int min_w, int min_h,
                       const struct app_ops *ops, void *state)
{
    int slot = 0;
    while (slot < WM_MAX_WINDOWS && windows[slot].used)
        slot++;
    if (slot == WM_MAX_WINDOWS)
        return NULL;

    struct window *win = &windows[slot];
    memset(win, 0, sizeof(*win));
    win->used = true;
    kstrlcpy(win->title, title, sizeof(win->title));
    w = imin(w, screen_w);
    h = imin(h, work_h);
    int step = opened++ % 6;
    int x = imin(120 + 32 * step, screen_w - w);
    int y = imin(60 + 28 * step, work_h - h);
    win->frame = (struct rect){imax(x, 0), imax(y, 0), w, h};
    win->min_w = imin(min_w, w);
    win->min_h = imin(min_h, h);
    win->ops = ops;
    win->state = state;
    z_top(slot);
    changed();
    klog("[wm] open %s at %d,%d size %dx%d", win->title, win->frame.x,
         win->frame.y, w, h);
    return win;
}

void wm_close(struct window *w)
{
    if (!w || !w->used)
        return;
    klog("[wm] close %s", w->title);
    damage_window(w);
    if (drag.win == w)
        drag.kind = DRAG_NONE, drag.win = NULL;
    if (last_title.win == w)
        last_title.win = NULL;
    z_remove((int)(w - windows));
    sys_free(w->state);
    memset(w, 0, sizeof(*w));
    changed();
}

void wm_focus(struct window *w)
{
    if (!w || !w->used)
        return;
    if (w->minimized) {
        w->minimized = false;
        klog("[wm] restore %s", w->title);
    } else if (wm_focused() == w) {
        return;
    }
    z_top((int)(w - windows));
    changed();
}

void wm_minimize(struct window *w)
{
    if (!w || !w->used || w->minimized)
        return;
    damage_window(w);
    w->minimized = true;
    z_bottom((int)(w - windows));
    changed();
    klog("[wm] minimize %s", w->title);
}

void wm_toggle_maximize(struct window *w)
{
    if (!w || !w->used)
        return;
    damage_window(w);
    if (w->maximized) {
        w->frame = w->saved;
    } else {
        w->saved = w->frame;
        w->frame = (struct rect){0, 0, screen_w, work_h};
    }
    w->maximized = !w->maximized;
    damage_window(w);
    klog("[wm] %s %s", w->maximized ? "maximize" : "restore", w->title);
}

void wm_cycle(void)
{
    if (count > 1 || (count == 1 && windows[order[0]].minimized))
        wm_focus(&windows[order[0]]); /* bring the bottom one up */
}

struct window *wm_at(int x, int y)
{
    for (int i = count - 1; i >= 0; i--) {
        struct window *w = &windows[order[i]];
        if (!w->minimized && rect_contains(w->frame, x, y))
            return w;
    }
    return NULL;
}

struct rect wm_content(const struct window *w)
{
    return (struct rect){w->frame.x + 1, w->frame.y + WM_TITLE_H,
                         w->frame.w - 2, w->frame.h - WM_TITLE_H - 1};
}

void wm_invalidate(struct window *w)
{
    if (w && w->used && !w->minimized)
        damage_add(w->frame);
}

static struct rect button_rect(const struct window *w, enum button b)
{
    int from_right = (BTN_CLOSE - b + 1) * WM_BUTTON_W;
    return (struct rect){w->frame.x + w->frame.w - from_right, w->frame.y,
                         WM_BUTTON_W, WM_TITLE_H};
}

static enum button button_at(const struct window *w, int x, int y)
{
    for (enum button b = BTN_MIN; b <= BTN_CLOSE; b++)
        if (rect_contains(button_rect(w, b), x, y))
            return b;
    return BTN_NONE;
}

static int edges_at(const struct window *w, int x, int y)
{
    struct rect f = w->frame;
    if (w->maximized || y < f.y + WM_TITLE_H)
        return 0;
    int e = 0;
    if (x < f.x + WM_GRIP)
        e |= EDGE_LEFT;
    if (x >= f.x + f.w - WM_GRIP)
        e |= EDGE_RIGHT;
    if (y >= f.y + f.h - WM_GRIP)
        e |= EDGE_BOTTOM;
    return e;
}

bool wm_pointer_down(int x, int y, uint64_t ms)
{
    struct window *w = wm_at(x, y);
    if (!w)
        return false;
    wm_focus(w);

    drag.win = w;
    drag.x = x;
    drag.y = y;
    drag.start = w->frame;
    drag.moved = false;
    drag.button = button_at(w, x, y);
    drag.edges = edges_at(w, x, y);

    if (drag.button != BTN_NONE) {
        drag.kind = DRAG_BUTTON;
    } else if (drag.edges) {
        drag.kind = DRAG_RESIZE;
    } else if (y < w->frame.y + WM_TITLE_H) {
        if (last_title.win == w && ms - last_title.ms < DOUBLE_CLICK_MS &&
            iabs(x - last_title.x) < 5 && iabs(y - last_title.y) < 5) {
            last_title.win = NULL;
            drag.kind = DRAG_NONE;
            wm_toggle_maximize(w);
        } else {
            last_title.win = w;
            last_title.ms = ms;
            last_title.x = x;
            last_title.y = y;
            drag.kind = DRAG_MOVE;
        }
    } else {
        struct rect c = wm_content(w);
        drag.kind = DRAG_CONTENT;
        /* last: the handler is allowed to open or close windows */
        if (rect_contains(c, x, y) && w->ops->click) {
            wm_invalidate(w);
            w->ops->click(w, x - c.x, y - c.y);
        }
    }
    return true;
}

static void set_frame(struct window *w, struct rect r)
{
    damage_window(w);
    w->frame = r;
    damage_window(w);
}

void wm_pointer_move(int x, int y)
{
    struct window *w = drag.win;
    if (!w || (drag.kind != DRAG_MOVE && drag.kind != DRAG_RESIZE))
        return;
    int dx = x - drag.x, dy = y - drag.y;
    if (!drag.moved && iabs(dx) < 3 && iabs(dy) < 3)
        return; /* a shaky click is not a drag */
    drag.moved = true;
    last_title.win = NULL;
    struct rect r = drag.start;

    if (drag.kind == DRAG_MOVE) {
        if (w->maximized) {
            /* dragging a maximised window restores it under the pointer */
            int grab = (drag.x - w->frame.x) * w->saved.w / w->frame.w;
            damage_window(w);
            w->maximized = false;
            w->frame = w->saved;
            w->frame.x = drag.x - grab;
            w->frame.y = 0;
            drag.start = w->frame;
            r = drag.start;
        }
        r.x = imax(80 - r.w, imin(r.x + dx, screen_w - 80));
        r.y = imax(0, imin(r.y + dy, work_h - WM_TITLE_H));
    } else {
        if (drag.edges & EDGE_RIGHT)
            r.w = imax(w->min_w, imin(drag.start.w + dx, screen_w));
        if (drag.edges & EDGE_LEFT) {
            r.w = imax(w->min_w, imin(drag.start.w - dx, screen_w));
            r.x = drag.start.x + drag.start.w - r.w;
        }
        if (drag.edges & EDGE_BOTTOM)
            r.h = imax(w->min_h, imin(drag.start.h + dy, work_h - r.y));
    }
    set_frame(w, r);
}

void wm_pointer_up(int x, int y)
{
    struct window *w = drag.win;
    enum drag_kind kind = drag.kind;
    drag.kind = DRAG_NONE;
    drag.win = NULL;
    if (!w || !w->used)
        return;

    if (kind == DRAG_BUTTON && button_at(w, x, y) == drag.button) {
        /* buttons act on release, so sliding away cancels */
        if (drag.button == BTN_MIN)
            wm_minimize(w);
        else if (drag.button == BTN_MAX)
            wm_toggle_maximize(w);
        else
            wm_close(w);
    } else if (kind == DRAG_MOVE && drag.moved) {
        klog("[wm] moved %s to %d,%d", w->title, w->frame.x, w->frame.y);
    } else if (kind == DRAG_RESIZE && drag.moved) {
        klog("[wm] resized %s to %dx%d", w->title, w->frame.w, w->frame.h);
    }
}

bool wm_captured(void) { return drag.kind != DRAG_NONE; }

void wm_wheel(int x, int y, int delta)
{
    struct window *w = wm_at(x, y);
    if (w && w->ops->scroll) {
        wm_invalidate(w);
        w->ops->scroll(w, delta);
    }
}

void wm_key(const struct input_event *e)
{
    struct window *w = wm_focused();
    if (w && w->ops->key && e->pressed) {
        wm_invalidate(w);
        w->ops->key(w, e); /* may close the window */
    }
}

void wm_tick(uint64_t ms)
{
    for (int i = 0; i < WM_MAX_WINDOWS; i++) {
        struct window *w = &windows[i];
        if (w->used && !w->minimized && w->ops->tick && w->ops->tick(w, ms))
            wm_invalidate(w);
    }
}

static void paint_button(struct surface *s, const struct window *w,
                         enum button b, uint32_t color)
{
    struct rect r = button_rect(w, b);
    int cx = r.x + r.w / 2, cy = r.y + r.h / 2;
    if (b == BTN_MIN) {
        gfx_fill(s, (struct rect){cx - 5, cy + 3, 11, 2}, color);
    } else if (b == BTN_MAX) {
        gfx_frame(s, (struct rect){cx - 5, cy - 5, 11, 11}, color);
        if (w->maximized)
            gfx_fill(s, (struct rect){cx - 5, cy - 4, 11, 2}, color);
    } else {
        gfx_line(s, cx - 4, cy - 4, cx + 4, cy + 4, color);
        gfx_line(s, cx - 3, cy - 4, cx + 5, cy + 4, color);
        gfx_line(s, cx + 4, cy - 4, cx - 4, cy + 4, color);
        gfx_line(s, cx + 5, cy - 4, cx - 3, cy + 4, color);
    }
}

void wm_paint(struct surface *s)
{
    const struct theme *t = theme();
    struct window *focused = wm_focused();
    struct rect outer = s->clip;

    for (int i = 0; i < count; i++) {
        struct window *w = &windows[order[i]];
        struct rect f = w->frame;
        if (w->minimized ||
            !rect_intersect(rect_grow(f, WM_SHADOW), outer, NULL))
            continue;
        bool active = w == focused;

        gfx_blend(s, (struct rect){f.x + 4, f.y + f.h, f.w, 5}, 0, 60);
        gfx_blend(s, (struct rect){f.x + f.w, f.y + 4, 5, f.h - 4}, 0, 60);
        gfx_fill(s, f, t->window);
        gfx_fill(s, (struct rect){f.x, f.y, f.w, WM_TITLE_H},
                 active ? t->title_active : t->title_inactive);
        if (active)
            gfx_fill(s, (struct rect){f.x, f.y, f.w, 2}, t->accent);
        gfx_text_n(s, f.x + 10, f.y + 7, w->title,
                   (f.w - 3 * WM_BUTTON_W - 16) / CHAR_W,
                   active ? t->text : t->text_dim);
        for (enum button b = BTN_MIN; b <= BTN_CLOSE; b++)
            paint_button(s, w, b, active ? t->text : t->text_dim);

        struct rect c = wm_content(w), visible;
        if (rect_intersect(c, outer, &visible)) {
            s->clip = visible; /* apps cannot draw outside their window */
            w->ops->paint(w, s, c);
            s->clip = outer;
        }
        gfx_frame(s, f, active ? t->accent : t->border);
    }
}
