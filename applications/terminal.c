/* Terminal with a small built-in shell. No filesystem commands yet. */
#include "desktop.h"
#include "sys.h"
#include "theme.h"

#define COLS 80
#define ROWS 200
#define INPUT_MAX 120
#define HISTORY 16

struct terminal {
    char lines[ROWS][COLS + 1];
    int count, scroll; /* scroll = lines above the bottom */
    char input[INPUT_MAX];
    int len;
    char history[HISTORY][INPUT_MAX];
    int history_count, history_pos;
    bool greeted, want_close;
};

static void add_line(struct terminal *t, const char *s, int len)
{
    if (t->count == ROWS) {
        memmove(t->lines[0], t->lines[1], (ROWS - 1) * sizeof(t->lines[0]));
        t->count--;
    }
    memcpy(t->lines[t->count], s, (size_t)len);
    t->lines[t->count][len] = '\0';
    t->count++;
}

/* Print text, splitting at newlines and wrapping long lines. */
static void print(struct terminal *t, const char *s)
{
    do {
        int n = 0;
        while (n < COLS && s[n] && s[n] != '\n')
            n++;
        add_line(t, s, n);
        s += n;
        if (*s == '\n')
            s++;
    } while (*s);
}

static void printf_line(struct terminal *t, const char *fmt, ...)
    __attribute__((format(printf, 2, 3)));

static void printf_line(struct terminal *t, const char *fmt, ...)
{
    char buf[200];
    va_list ap;
    va_start(ap, fmt);
    kvsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    print(t, buf);
}

static void greet(struct terminal *t)
{
    if (t->greeted)
        return;
    t->greeted = true;
    print(t, OS_NAME " " OS_VERSION " shell. Type 'help' for commands.");
}

static const char *skip_spaces(const char *s)
{
    while (*s == ' ')
        s++;
    return s;
}

static bool open_by_name(const char *name)
{
    static const char *const names[APP_COUNT] = {
        "terminal", "monitor", "calculator", "settings", "about",
    };
    for (int i = 0; i < APP_COUNT; i++)
        if (!strcmp(name, names[i])) {
            desktop_open((enum app_id)i);
            return true;
        }
    return false;
}

static void run_one(struct terminal *t, const char *line)
{
    char cmd[16];
    int n = 0;
    line = skip_spaces(line);
    while (line[n] && line[n] != ' ' && n < (int)sizeof(cmd) - 1) {
        cmd[n] = line[n];
        n++;
    }
    cmd[n] = '\0';
    while (line[n] && line[n] != ' ')
        n++;
    const char *args = skip_spaces(line + n);
    if (!cmd[0])
        return;
    klog("[terminal] command: %s", cmd);

    if (!strcmp(cmd, "help")) {
        print(t, "help  ver  clear  echo TEXT  history  exit\n"
                 "uptime  date  mem  cpu  input  log\n"
                 "open terminal|monitor|calculator|settings|about\n"
                 "theme dark|light  reboot  shutdown\n"
                 "Separate several commands with ';'.\n"
                 "File commands are not available: there is no filesystem yet.");
    } else if (!strcmp(cmd, "ver")) {
        print(t, OS_NAME " " OS_VERSION " (x86-64)");
    } else if (!strcmp(cmd, "clear")) {
        t->count = 0;
    } else if (!strcmp(cmd, "echo")) {
        print(t, args);
    } else if (!strcmp(cmd, "uptime")) {
        uint64_t s = sys_uptime_ms() / 1000;
        printf_line(t, "up %luh %lum %lus", s / 3600, s / 60 % 60, s % 60);
    } else if (!strcmp(cmd, "date")) {
        struct sys_time now;
        sys_time(&now);
        printf_line(t, "%04d-%02d-%02d %02d:%02d:%02d", now.year, now.month,
                    now.day, now.hour, now.minute, now.second);
    } else if (!strcmp(cmd, "mem")) {
        struct sys_meminfo m;
        sys_meminfo(&m);
        printf_line(t, "physical: %lu KiB free of %lu KiB", m.phys_free_kb,
                    m.phys_total_kb);
        printf_line(t, "heap:     %lu KiB used of %lu KiB", m.heap_used_kb,
                    m.heap_total_kb);
    } else if (!strcmp(cmd, "cpu")) {
        print(t, sys_cpu_name());
    } else if (!strcmp(cmd, "input")) {
        struct sys_input_stats s;
        sys_input_stats(&s);
        printf_line(t, "keyboard events %lu, mouse events %lu, dropped %lu",
                    s.key_events, s.mouse_events, s.dropped_events);
    } else if (!strcmp(cmd, "log")) {
        /* copy the count first: printing here does not add log lines */
        for (int i = 0, total = log_count(); i < total; i++)
            print(t, log_line(i));
    } else if (!strcmp(cmd, "history")) {
        for (int i = 0; i < t->history_count; i++)
            printf_line(t, "%2d  %s", i + 1, t->history[i]);
    } else if (!strcmp(cmd, "open")) {
        if (!open_by_name(args))
            printf_line(t, "open: unknown app '%s'", args);
    } else if (!strcmp(cmd, "theme")) {
        if (!strcmp(args, "dark") || !strcmp(args, "light")) {
            theme_set(args[0] == 'l', theme_accent());
            desktop_theme_changed();
        } else {
            print(t, "usage: theme dark|light");
        }
    } else if (!strcmp(cmd, "reboot")) {
        desktop_ask_power(true);
    } else if (!strcmp(cmd, "shutdown")) {
        desktop_ask_power(false);
    } else if (!strcmp(cmd, "exit")) {
        t->want_close = true;
    } else {
        printf_line(t, "%s: unknown command (try 'help')", cmd);
    }
}

static void submit(struct terminal *t)
{
    printf_line(t, "> %s", t->input);
    if (t->len) {
        if (t->history_count == HISTORY) {
            memmove(t->history[0], t->history[1],
                    (HISTORY - 1) * sizeof(t->history[0]));
            t->history_count--;
        }
        kstrlcpy(t->history[t->history_count++], t->input, INPUT_MAX);
    }
    t->history_pos = t->history_count;

    char line[INPUT_MAX];
    kstrlcpy(line, t->input, sizeof(line));
    t->len = 0;
    t->input[0] = '\0';

    char *start = line;
    for (char *p = line;; p++) {
        if (*p == ';' || !*p) {
            bool end = !*p;
            *p = '\0';
            run_one(t, start);
            if (end)
                break;
            start = p + 1;
        }
    }
}

static void recall(struct terminal *t, int pos)
{
    if (pos < 0 || pos > t->history_count)
        return;
    t->history_pos = pos;
    kstrlcpy(t->input, pos == t->history_count ? "" : t->history[pos],
             INPUT_MAX);
    t->len = (int)strlen(t->input);
}

static void scroll_by(struct terminal *t, int lines)
{
    t->scroll += lines;
    if (t->scroll > t->count - 1)
        t->scroll = t->count - 1;
    if (t->scroll < 0)
        t->scroll = 0;
}

static void terminal_key(struct window *w, const struct input_event *e)
{
    struct terminal *t = w->state;
    greet(t);
    if (e->key == KEY_PGUP) {
        scroll_by(t, 8);
        return;
    }
    if (e->key == KEY_PGDN) {
        scroll_by(t, -8);
        return;
    }
    t->scroll = 0;
    if (e->key == KEY_UP) {
        recall(t, t->history_pos - 1);
    } else if (e->key == KEY_DOWN) {
        recall(t, t->history_pos + 1);
    } else if (e->ch == '\n') {
        submit(t);
        if (t->want_close)
            wm_close(w); /* frees t: nothing may follow */
    } else if (e->ch == '\b') {
        if (t->len)
            t->input[--t->len] = '\0';
    } else if (e->ch >= ' ' && e->ch <= '~' && !(e->mods & MOD_CTRL) &&
               t->len < INPUT_MAX - 1) {
        t->input[t->len++] = e->ch;
        t->input[t->len] = '\0';
    }
}

static void terminal_scroll(struct window *w, int delta)
{
    scroll_by(w->state, -3 * delta);
}

static void terminal_paint(struct window *w, struct surface *s, struct rect c)
{
    struct terminal *t = w->state;
    greet(t);
    gfx_fill(s, c, 0x0A101C);

    int rows = (c.h - 8) / CHAR_H;
    if (rows < 1)
        return;
    int cols = (c.w - 12) / CHAR_W;
    /* the prompt is the line after the last output line */
    int total = t->count + 1;
    int first = total - rows - t->scroll;
    if (first < 0)
        first = 0;

    for (int row = 0; row < rows && first + row < total; row++) {
        int y = c.y + 4 + row * CHAR_H;
        if (first + row < t->count) {
            gfx_text_n(s, c.x + 6, y, t->lines[first + row], cols, 0xCFE3F5);
        } else {
            int room = cols - 3;
            const char *tail = t->input + (t->len > room && room > 0
                                               ? t->len - room : 0);
            gfx_text(s, c.x + 6, y, ">", theme()->accent);
            gfx_text(s, c.x + 6 + 2 * CHAR_W, y, tail, 0xFFFFFF);
            gfx_fill(s, (struct rect){
                         c.x + 6 + (2 + (int)strlen(tail)) * CHAR_W, y, 7,
                         CHAR_H}, theme()->accent);
        }
    }
}

int terminal_line_count(const struct window *w)
{
    return ((const struct terminal *)w->state)->count;
}

const char *terminal_line(const struct window *w, int index)
{
    const struct terminal *t = w->state;
    return (index >= 0 && index < t->count) ? t->lines[index] : "";
}

const struct app_info app_terminal = {
    .name = "Terminal",
    .w = 660, .h = 420, .min_w = 320, .min_h = 160,
    .state_size = sizeof(struct terminal),
    .ops = {.paint = terminal_paint, .key = terminal_key,
            .scroll = terminal_scroll},
};
