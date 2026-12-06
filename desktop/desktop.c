#include "desktop.h"
#include "compositor.h"
#include "sys.h"
#include "theme.h"

#define ICON_W 80
#define ICON_H 74
#define START_W 300
#define START_H 430
#define MENU_W 190
#define MENU_ITEM_H 26
#define DIALOG_W 320
#define DIALOG_H 130
#define RECENT_MAX 3
#define TOAST_MS 6000
#define DOUBLE_CLICK_MS 500

const struct app_info *const app_table[APP_COUNT] = {
    [APP_TERMINAL] = &app_terminal,
    [APP_MONITOR] = &app_monitor,
    [APP_CALCULATOR] = &app_calculator,
    [APP_SETTINGS] = &app_settings,
    [APP_ABOUT] = &app_about,
};

/* The start menu lists apps in rows 88..238 px; a sixth row would overlap the
 * Recent list. To add more apps, enlarge START_H and move the Recent offsets in
 * start_recent_row() and paint_start_menu(), then raise this limit. */
_Static_assert(APP_COUNT <= 5, "start menu has room for only 5 apps");

enum menu_item {
    MENU_TERMINAL, MENU_MONITOR, MENU_SETTINGS, MENU_THEME, MENU_ARRANGE,
    MENU_REFRESH, MENU_ABOUT, MENU_COUNT
};
static const char *const menu_labels[MENU_COUNT] = {
    "Open Terminal", "System Monitor", "Settings", "Toggle theme",
    "Arrange icons", "Refresh", "About",
};

enum dialog { DIALOG_NONE, DIALOG_SHUTDOWN, DIALOG_RESTART };

static struct surface back, wall;
static int sw, sh;
static int px, py;     /* pointer */
static uint8_t held;   /* mouse buttons currently down */
static uint64_t now_ms, toast_until, next_clock_ms;
static struct sys_time clock_now;
static unsigned seen_generation;
static struct desktop_settings settings;

static bool start_open;
static char search[24];
static int search_len;
static bool menu_open;
static int menu_x, menu_y;
static enum dialog dialog;
static char toast[64];

static struct {
    int x, y;
} icons[APP_COUNT];
static int selected, dragging, grab_x, grab_y, press_x, press_y;
static bool icon_moved;
static int last_icon;
static uint64_t last_icon_ms;

static int recent[RECENT_MAX], recent_count;

static int imax(int a, int b) { return a > b ? a : b; }
static int imin(int a, int b) { return a < b ? a : b; }
static int iabs(int v) { return v < 0 ? -v : v; }

/* ---- geometry (shared by painting and hit testing) ---------------------- */

static struct rect taskbar_rect(void)
{
    return (struct rect){0, sh - TASKBAR_H, sw, TASKBAR_H};
}

static struct rect start_button(void)
{
    return (struct rect){4, sh - TASKBAR_H + 4, 48, TASKBAR_H - 8};
}

static struct rect task_button(int index, int total)
{
    int w = imin(150, (sw - 60 - 110) / imax(total, 1) - 4);
    return (struct rect){60 + index * (w + 4), sh - TASKBAR_H + 4, w,
                         TASKBAR_H - 8};
}

static struct rect start_rect(void)
{
    return (struct rect){4, sh - TASKBAR_H - START_H - 4, START_W, START_H};
}

static struct rect start_app_row(int row)
{
    struct rect m = start_rect();
    return (struct rect){m.x + 8, m.y + 88 + row * 30, m.w - 16, 28};
}

static struct rect start_recent_row(int row)
{
    struct rect m = start_rect();
    return (struct rect){m.x + 8, m.y + 266 + row * 28, m.w - 16, 26};
}

static struct rect start_power(bool restart)
{
    struct rect m = start_rect();
    return (struct rect){m.x + (restart ? 8 : 154), m.y + m.h - 40, 138, 30};
}

static struct rect menu_rect(void)
{
    return (struct rect){menu_x, menu_y, MENU_W, MENU_COUNT * MENU_ITEM_H + 8};
}

static struct rect menu_row(int i)
{
    return (struct rect){menu_x + 4, menu_y + 4 + i * MENU_ITEM_H, MENU_W - 8,
                         MENU_ITEM_H};
}

static struct rect dialog_rect(void)
{
    return (struct rect){(sw - DIALOG_W) / 2, (sh - DIALOG_H) / 2, DIALOG_W,
                         DIALOG_H};
}

static struct rect dialog_button(bool ok)
{
    struct rect d = dialog_rect();
    return (struct rect){d.x + (ok ? 60 : 172), d.y + 80, 90, 30};
}

static struct rect toast_rect(void)
{
    return (struct rect){sw - 340, sh - TASKBAR_H - 56, 330, 46};
}

static struct rect icon_rect(int i)
{
    return (struct rect){icons[i].x, icons[i].y, ICON_W, ICON_H};
}

static struct rect cursor_rect(void) { return (struct rect){px, py, 12, 19}; }

/* ---- state changes ------------------------------------------------------ */

static void arrange_icons(void)
{
    for (int i = 0; i < APP_COUNT; i++) {
        icons[i].x = 12;
        icons[i].y = 12 + i * (ICON_H + 8);
    }
}

static void set_start(bool open)
{
    if (start_open == open)
        return;
    start_open = open;
    search_len = 0;
    search[0] = '\0';
    damage_add(rect_grow(start_rect(), 6));
    damage_add(taskbar_rect());
    klog("[desktop] start menu %s", open ? "open" : "closed");
}

static void set_menu(bool open)
{
    if (menu_open)
        damage_add(rect_grow(menu_rect(), 6));
    menu_open = open;
    if (open)
        damage_add(rect_grow(menu_rect(), 6));
}

static void set_dialog(enum dialog d)
{
    dialog = d;
    damage_add(rect_grow(dialog_rect(), 6));
}

static void draw_wallpaper(void)
{
    const struct theme *t = theme();
    gfx_clip(&wall, (struct rect){0, 0, sw, sh});
    gfx_vgradient(&wall, (struct rect){0, 0, sw, sh}, t->wall_top,
                  t->wall_bottom);
    gfx_disc(&wall, sw * 3 / 4, sh * 5 / 6, sh / 2, t->accent, 18);
    gfx_disc(&wall, sw * 7 / 8, sh * 3 / 4, sh / 3, t->accent, 18);
    gfx_disc(&wall, sw * 2 / 3, sh, sh / 3, t->accent, 22);
    gfx_text(&wall, sw - 15 * CHAR_W - 12, sh - TASKBAR_H - 22, OS_NAME " ",
             t->text_dim);
}

void desktop_theme_changed(void)
{
    draw_wallpaper();
    damage_all();
}

void desktop_init(uint32_t *back_px, uint32_t *wall_px, int width, int height)
{
    sw = width;
    sh = height;
    gfx_surface(&back, back_px, width, height, width);
    gfx_surface(&wall, wall_px, width, height, width);
    damage_init(width, height);
    wm_init(width, height - TASKBAR_H);

    px = width / 2;
    py = height / 2;
    held = 0;
    start_open = menu_open = false;
    dialog = DIALOG_NONE;
    selected = dragging = last_icon = -1;
    recent_count = 0;
    toast_until = 0;
    next_clock_ms = 0;
    seen_generation = 0;
    now_ms = 0;
    settings = (struct desktop_settings){.mouse_speed = 1, .clock_24h = true};
    theme_set(false, 0);
    arrange_icons();
    sys_time(&clock_now);
    desktop_theme_changed();
}

struct desktop_settings *desktop_settings(void) { return &settings; }

void desktop_screen_size(int *w, int *h)
{
    *w = sw;
    *h = sh;
}

void desktop_pointer(int *x, int *y)
{
    *x = px;
    *y = py;
}

bool desktop_start_open(void) { return start_open; }
bool desktop_context_open(void) { return menu_open; }
bool desktop_dialog_open(void) { return dialog != DIALOG_NONE; }

void desktop_notify(const char *message)
{
    kstrlcpy(toast, message, sizeof(toast));
    toast_until = now_ms + TOAST_MS;
    damage_add(rect_grow(toast_rect(), 6)); /* and shadow */
}

void desktop_ask_power(bool restart)
{
    set_start(false);
    set_menu(false);
    set_dialog(restart ? DIALOG_RESTART : DIALOG_SHUTDOWN);
}

struct window *desktop_open(enum app_id id)
{
    const struct app_info *a = app_table[id];
    void *state = NULL;
    if (a->state_size && !(state = sys_alloc(a->state_size))) {
        desktop_notify("Not enough memory to open the app");
        return NULL;
    }
    struct window *w = wm_open(a->name, a->w, a->h, a->min_w, a->min_h,
                               &a->ops, state);
    if (!w) {
        sys_free(state);
        desktop_notify("Too many windows are open");
        return NULL;
    }

    int found = 0;
    while (found < recent_count && recent[found] != (int)id)
        found++;
    if (found == recent_count && recent_count < RECENT_MAX)
        recent_count++;
    for (int i = imin(found, RECENT_MAX - 1); i > 0; i--)
        recent[i] = recent[i - 1];
    recent[0] = id;
    if (start_open)
        damage_add(start_rect()); /* the Recent list changed */
    return w;
}

static char lower(char c) { return (c >= 'A' && c <= 'Z') ? c + 32 : c; }

static bool matches_search(const char *name)
{
    if (!search_len)
        return true;
    for (; *name; name++) {
        int i = 0;
        while (i < search_len && name[i] && lower(name[i]) == lower(search[i]))
            i++;
        if (i == search_len)
            return true;
    }
    return false;
}

/* The row-th application that matches the search box, or -1. */
static int filtered_app(int row)
{
    for (int id = 0; id < APP_COUNT; id++)
        if (matches_search(app_table[id]->name) && row-- == 0)
            return id;
    return -1;
}

static void launch_from_start(int id)
{
    if (id < 0)
        return;
    set_start(false);
    desktop_open((enum app_id)id);
}

static void menu_activate(int item)
{
    set_menu(false);
    switch (item) {
    case MENU_TERMINAL: desktop_open(APP_TERMINAL); break;
    case MENU_MONITOR: desktop_open(APP_MONITOR); break;
    case MENU_SETTINGS: desktop_open(APP_SETTINGS); break;
    case MENU_ABOUT: desktop_open(APP_ABOUT); break;
    case MENU_THEME:
        theme_set(!theme_is_light(), theme_accent());
        desktop_theme_changed();
        break;
    case MENU_ARRANGE:
        arrange_icons();
        damage_all();
        break;
    case MENU_REFRESH:
        selected = -1;
        damage_all();
        break;
    }
}

static void dialog_confirm(void)
{
    enum dialog d = dialog;
    set_dialog(DIALOG_NONE);
    if (d == DIALOG_RESTART)
        sys_reboot();
    else if (d == DIALOG_SHUTDOWN)
        sys_shutdown();
}

/* Collect open windows in slot order for the taskbar. */
static int task_windows(struct window **out)
{
    int n = 0;
    for (int i = 0; i < WM_MAX_WINDOWS; i++)
        if (wm_slot(i))
            out[n++] = wm_slot(i);
    return n;
}

/* ---- input -------------------------------------------------------------- */

static void click_taskbar(void)
{
    if (rect_contains(start_button(), px, py)) {
        set_start(!start_open);
        return;
    }
    set_start(false);
    struct window *list[WM_MAX_WINDOWS];
    int n = task_windows(list);
    for (int i = 0; i < n; i++) {
        if (!rect_contains(task_button(i, n), px, py))
            continue;
        if (wm_focused() == list[i])
            wm_minimize(list[i]);
        else
            wm_focus(list[i]);
        return;
    }
}

static void click_start_menu(void)
{
    for (int row = 0; row < APP_COUNT; row++)
        if (rect_contains(start_app_row(row), px, py)) {
            launch_from_start(filtered_app(row));
            return;
        }
    for (int row = 0; row < recent_count; row++)
        if (rect_contains(start_recent_row(row), px, py)) {
            launch_from_start(recent[row]);
            return;
        }
    if (rect_contains(start_power(true), px, py))
        desktop_ask_power(true);
    else if (rect_contains(start_power(false), px, py))
        desktop_ask_power(false);
}

static void left_down(void)
{
    if (dialog != DIALOG_NONE) { /* modal */
        if (rect_contains(dialog_button(true), px, py))
            dialog_confirm();
        else if (rect_contains(dialog_button(false), px, py))
            set_dialog(DIALOG_NONE);
        return;
    }
    if (menu_open) {
        for (int i = 0; i < MENU_COUNT; i++)
            if (rect_contains(menu_row(i), px, py)) {
                menu_activate(i);
                return;
            }
        set_menu(false);
        return;
    }
    if (rect_contains(taskbar_rect(), px, py)) {
        click_taskbar();
        return;
    }
    if (start_open) {
        if (rect_contains(start_rect(), px, py)) {
            click_start_menu();
            return;
        }
        set_start(false);
    }
    if (wm_pointer_down(px, py, now_ms))
        return;

    int hit = -1;
    for (int i = APP_COUNT - 1; i >= 0 && hit < 0; i--)
        if (rect_contains(icon_rect(i), px, py))
            hit = i;
    if (selected >= 0)
        damage_add(icon_rect(selected));
    selected = hit;
    if (hit < 0)
        return;
    damage_add(icon_rect(hit));

    if (last_icon == hit && now_ms - last_icon_ms < DOUBLE_CLICK_MS) {
        last_icon = -1;
        desktop_open((enum app_id)hit);
        return;
    }
    last_icon = hit;
    last_icon_ms = now_ms;
    dragging = hit;
    icon_moved = false;
    press_x = px;
    press_y = py;
    grab_x = px - icons[hit].x;
    grab_y = py - icons[hit].y;
}

static void right_down(void)
{
    if (dialog != DIALOG_NONE || rect_contains(taskbar_rect(), px, py))
        return;
    if (wm_at(px, py) || (start_open && rect_contains(start_rect(), px, py)))
        return;
    set_start(false);
    set_menu(false);
    menu_x = imin(px, sw - MENU_W - 2);
    menu_y = imin(py, sh - TASKBAR_H - (MENU_COUNT * MENU_ITEM_H + 8) - 2);
    set_menu(true);
    klog("[desktop] context menu open");
}

static void pointer_moved(void)
{
    if (wm_captured()) {
        wm_pointer_move(px, py);
    } else if (dragging >= 0) {
        if (!icon_moved && iabs(px - press_x) < 4 && iabs(py - press_y) < 4)
            return;
        icon_moved = true;
        last_icon = -1;
        damage_add(icon_rect(dragging));
        icons[dragging].x = imax(0, imin(px - grab_x, sw - ICON_W));
        icons[dragging].y =
            imax(0, imin(py - grab_y, sh - TASKBAR_H - ICON_H));
        damage_add(icon_rect(dragging));
    }
    /* hover highlights */
    if (dialog != DIALOG_NONE)
        damage_add(dialog_rect());
    if (menu_open)
        damage_add(menu_rect());
    if (start_open)
        damage_add(start_rect());
}

static void mouse_event(const struct input_event *e)
{
    int nx = imax(0, imin(px + e->dx * settings.mouse_speed, sw - 1));
    int ny = imax(0, imin(py + e->dy * settings.mouse_speed, sh - 1));
    if (nx != px || ny != py) {
        damage_add(cursor_rect());
        px = nx;
        py = ny;
        damage_add(cursor_rect());
        pointer_moved();
    }

    uint8_t pressed = e->buttons & ~held;
    uint8_t released = held & ~e->buttons;
    held = e->buttons;

    if (pressed & MOUSE_LEFT)
        left_down();
    if (pressed & MOUSE_RIGHT)
        right_down();
    if (released & MOUSE_LEFT) {
        wm_pointer_up(px, py);
        dragging = -1;
    }
    if (e->wheel && dialog == DIALOG_NONE && !start_open && !menu_open)
        wm_wheel(px, py, e->wheel);
}

static void key_event(const struct input_event *e)
{
    if (!e->pressed)
        return;
    if (dialog != DIALOG_NONE) {
        if (e->ch == '\n' && !e->repeat)
            dialog_confirm();
        else if (e->key == KEY_ESC)
            set_dialog(DIALOG_NONE);
        return;
    }
    if (e->key == KEY_SUPER || (e->key == KEY_ESC && (e->mods & MOD_CTRL))) {
        if (!e->repeat) {
            set_menu(false);
            set_start(!start_open);
        }
        return;
    }
    if (e->key == KEY_TAB && (e->mods & (MOD_ALT | MOD_CTRL))) {
        wm_cycle();
        return;
    }
    if ((e->key == KEY_F4 && (e->mods & MOD_ALT)) ||
        (e->key == KEY_W && (e->mods & MOD_CTRL))) {
        if (!e->repeat)
            wm_close(wm_focused());
        return;
    }
    if (start_open) {
        if (e->key == KEY_ESC) {
            set_start(false);
        } else if (e->ch == '\n') {
            launch_from_start(filtered_app(0));
        } else if (e->ch == '\b') {
            if (search_len)
                search[--search_len] = '\0';
        } else if (e->ch >= ' ' && e->ch <= '~' &&
                   search_len < (int)sizeof(search) - 1) {
            search[search_len++] = e->ch;
            search[search_len] = '\0';
        }
        damage_add(start_rect());
        return;
    }
    if (menu_open && e->key == KEY_ESC) {
        set_menu(false);
        return;
    }
    wm_key(e);
}

void desktop_event(const struct input_event *e)
{
    if (e->type == INPUT_MOUSE)
        mouse_event(e);
    else if (e->type == INPUT_KEY)
        key_event(e);
}

void desktop_tick(uint64_t ms)
{
    now_ms = ms;
    if (ms >= next_clock_ms) {
        struct sys_time t;
        sys_time(&t);
        if (t.minute != clock_now.minute || t.day != clock_now.day)
            damage_add(taskbar_rect());
        clock_now = t;
        next_clock_ms = ms + 1000;
    }
    if (toast_until && ms >= toast_until) {
        toast_until = 0;
        damage_add(rect_grow(toast_rect(), 6)); /* and shadow */
    }
    wm_tick(ms);
}

/* ---- painting ----------------------------------------------------------- */

static void paint_icon_art(struct rect box, int id)
{
    const struct theme *t = theme();
    int x = box.x, y = box.y;
    gfx_round(&back, box, 8, id == APP_TERMINAL ? 0x0A101C : t->accent);
    uint32_t ink = id == APP_TERMINAL ? t->accent : t->accent_text;
    switch (id) {
    case APP_TERMINAL:
        gfx_text(&back, x + 8, y + 12, ">_", ink);
        break;
    case APP_MONITOR:
        gfx_fill(&back, (struct rect){x + 8, y + 22, 6, 10}, ink);
        gfx_fill(&back, (struct rect){x + 17, y + 14, 6, 18}, ink);
        gfx_fill(&back, (struct rect){x + 26, y + 8, 6, 24}, ink);
        break;
    case APP_CALCULATOR:
        gfx_fill(&back, (struct rect){x + 9, y + 7, 22, 7}, ink);
        for (int j = 0; j < 3; j++)
            for (int i = 0; i < 3; i++)
                gfx_fill(&back, (struct rect){x + 9 + i * 8, y + 18 + j * 6,
                                              6, 4}, ink);
        break;
    case APP_SETTINGS:
        for (int j = 0; j < 3; j++) {
            gfx_fill(&back, (struct rect){x + 8, y + 11 + j * 9, 24, 2}, ink);
            gfx_disc(&back, x + 14 + (j * 7) % 15, y + 12 + j * 9, 3, ink, 255);
        }
        break;
    default:
        gfx_text_scaled(&back, x + 12, y + 4, "i", ink, 2);
        break;
    }
}

static void paint_icons(void)
{
    static const char *const labels[APP_COUNT] = {
        "Terminal", "Monitor", "Calculator", "Settings", "About",
    };
    const struct theme *t = theme();
    for (int i = 0; i < APP_COUNT; i++) {
        struct rect r = icon_rect(i);
        if (!rect_intersect(r, back.clip, NULL))
            continue;
        if (i == selected) {
            gfx_blend(&back, r, t->accent, 60);
            gfx_frame(&back, r, t->accent);
        }
        paint_icon_art((struct rect){r.x + 20, r.y + 6, 40, 40}, i);
        gfx_text_center(&back, (struct rect){r.x, r.y + 50, r.w, 20},
                        labels[i], t->text);
    }
}

static void paint_button(struct rect r, const char *label, bool primary)
{
    const struct theme *t = theme();
    bool hover = rect_contains(r, px, py);
    gfx_round(&back, r, 4,
              primary ? t->accent : (hover ? t->panel_hi : t->field));
    if (hover)
        gfx_frame(&back, r, t->text_dim);
    gfx_text_center(&back, r, label, primary ? t->accent_text : t->text);
}

static void paint_taskbar(void)
{
    const struct theme *t = theme();
    struct rect bar = taskbar_rect();
    if (!rect_intersect(bar, back.clip, NULL))
        return;
    gfx_fill(&back, bar, t->panel);
    gfx_fill(&back, (struct rect){bar.x, bar.y, bar.w, 1}, t->border);

    struct rect s = start_button();
    gfx_round(&back, s, 6, start_open ? t->accent : t->panel_hi);
    gfx_text_center(&back, s, "N", start_open ? t->accent_text : t->accent);

    struct window *list[WM_MAX_WINDOWS];
    int n = task_windows(list);
    struct window *focused = wm_focused();
    for (int i = 0; i < n; i++) {
        struct rect r = task_button(i, n);
        bool active = list[i] == focused;
        gfx_round(&back, r, 4, active ? t->panel_hi : t->field);
        gfx_text_n(&back, r.x + 8, r.y + 8, list[i]->title,
                   (r.w - 16) / CHAR_W,
                   list[i]->minimized ? t->text_dim : t->text);
        int line = active ? r.w - 16 : 16; /* running indicator */
        gfx_fill(&back,
                 (struct rect){r.x + (r.w - line) / 2, r.y + r.h - 3, line, 3},
                 list[i]->minimized ? t->text_dim : t->accent);
    }

    char text[16];
    int hour = clock_now.hour;
    if (settings.clock_24h)
        ksnprintf(text, sizeof(text), "%02d:%02d", hour, clock_now.minute);
    else
        ksnprintf(text, sizeof(text), "%d:%02d %s",
                  hour % 12 ? hour % 12 : 12, clock_now.minute,
                  hour < 12 ? "AM" : "PM");
    gfx_text_center(&back, (struct rect){sw - 100, bar.y + 3, 96, 17}, text,
                    t->text);
    ksnprintf(text, sizeof(text), "%02d/%02d/%04d", clock_now.day,
              clock_now.month, clock_now.year);
    gfx_text_center(&back, (struct rect){sw - 100, bar.y + 20, 96, 17}, text,
                    t->text_dim);
}

static void paint_panel(struct rect r)
{
    const struct theme *t = theme();
    gfx_blend(&back, (struct rect){r.x + 4, r.y + 4, r.w, r.h}, 0, 70);
    gfx_fill(&back, r, t->panel);
    gfx_frame(&back, r, t->border);
}

static void paint_row(struct rect r, const char *label, int icon)
{
    const struct theme *t = theme();
    if (rect_contains(r, px, py))
        gfx_fill(&back, r, t->panel_hi);
    int text_x = r.x + 10;
    if (icon >= 0) {
        gfx_round(&back, (struct rect){r.x + 6, r.y + (r.h - 16) / 2, 16, 16},
                  3, t->accent);
        text_x = r.x + 30;
    }
    gfx_text(&back, text_x, r.y + (r.h - CHAR_H) / 2, label, t->text);
}

static void paint_start_menu(void)
{
    const struct theme *t = theme();
    struct rect m = start_rect();
    paint_panel(m);

    gfx_disc(&back, m.x + 26, m.y + 26, 14, t->accent, 255);
    gfx_text(&back, m.x + 22, m.y + 18, "U", t->accent_text);
    gfx_text(&back, m.x + 50, m.y + 11, "Local session", t->text);
    gfx_text(&back, m.x + 50, m.y + 27, "no user accounts yet", t->text_dim);

    struct rect box = {m.x + 8, m.y + 50, m.w - 16, 28};
    gfx_fill(&back, box, t->field);
    gfx_frame(&back, box, t->accent);
    gfx_text(&back, box.x + 8, box.y + 6,
             search_len ? search : "Type to search apps",
             search_len ? t->text : t->text_dim);

    for (int row = 0; row < APP_COUNT; row++) {
        int id = filtered_app(row);
        if (id >= 0)
            paint_row(start_app_row(row), app_table[id]->name, id);
    }
    if (filtered_app(0) < 0)
        gfx_text(&back, m.x + 18, m.y + 94, "No matching apps", t->text_dim);

    gfx_text(&back, m.x + 12, m.y + 244, "Recent", t->text_dim);
    for (int row = 0; row < recent_count; row++)
        paint_row(start_recent_row(row), app_table[recent[row]]->name, -1);

    paint_button(start_power(true), "Restart", false);
    paint_button(start_power(false), "Shut down", false);
}

static void paint_popups(void)
{
    const struct theme *t = theme();
    if (toast_until) {
        struct rect r = toast_rect();
        paint_panel(r);
        gfx_fill(&back, (struct rect){r.x, r.y, 4, r.h}, t->accent);
        gfx_text_n(&back, r.x + 14, r.y + 15, toast, (r.w - 24) / CHAR_W,
                   t->text);
    }
    if (start_open)
        paint_start_menu();
    if (menu_open) {
        paint_panel(menu_rect());
        for (int i = 0; i < MENU_COUNT; i++)
            paint_row(menu_row(i), menu_labels[i], -1);
    }
    if (dialog != DIALOG_NONE) {
        struct rect d = dialog_rect();
        paint_panel(d);
        gfx_frame(&back, d, t->accent);
        gfx_text_center(&back, (struct rect){d.x, d.y + 14, d.w, 20},
                        dialog == DIALOG_RESTART ? "Restart the computer?"
                                                 : "Shut down the computer?",
                        t->text);
        gfx_text_center(&back, (struct rect){d.x, d.y + 40, d.w, 20},
                        "Nothing is saved to disk yet.", t->text_dim);
        paint_button(dialog_button(true), "OK", true);
        paint_button(dialog_button(false), "Cancel", false);
    }
}

static void paint_cursor(void)
{
    static const char *const arrow[19] = {
        "X",           "XX",          "XoX",        "XooX",
        "XoooX",       "XooooX",      "XoooooX",    "XooooooX",
        "XoooooooX",   "XooooooooX",  "XoooooooooX", "XooooooXXXXX",
        "XoooXooX",    "XooXXooX",    "XoX  XooX",  "XX   XooX",
        "X     XooX",  "      XooX",  "       XX",
    };
    gfx_mask(&back, px, py, arrow, 19, 0x000000, 0xFFFFFF);
}

void desktop_compose(void (*present)(struct rect r))
{
    if (wm_generation() != seen_generation) {
        seen_generation = wm_generation();
        damage_add(taskbar_rect());
    }
    struct rect rects[DAMAGE_MAX];
    int n = damage_take(rects);
    for (int i = 0; i < n; i++) {
        gfx_clip(&back, rects[i]);
        gfx_blit(&back, &wall, rects[i]);
        paint_icons();
        wm_paint(&back);
        paint_taskbar();
        paint_popups();
        paint_cursor();
        if (present)
            present(rects[i]);
    }
    gfx_clip(&back, (struct rect){0, 0, sw, sh});
}
