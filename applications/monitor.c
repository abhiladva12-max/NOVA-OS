/* System Monitor: shows real values from the kernel, refreshed every second. */
#include "desktop.h"
#include "sys.h"
#include "theme.h"

struct monitor {
    uint64_t next_ms;
};

static void bar(struct surface *s, struct rect r, uint64_t used, uint64_t total)
{
    const struct theme *t = theme();
    gfx_fill(s, r, t->field);
    if (total)
        gfx_fill(s, (struct rect){r.x, r.y, (int)(used * (uint64_t)r.w / total),
                                  r.h}, t->accent);
    gfx_frame(s, r, t->border);
}

static void monitor_paint(struct window *w, struct surface *s, struct rect c)
{
    (void)w;
    const struct theme *t = theme();
    char line[128];
    int x = c.x + 12, y = c.y + 10, cols = (c.w - 24) / CHAR_W;

    gfx_text(s, x, y, "CPU", t->text_dim);
    gfx_text_n(s, x + 64, y, sys_cpu_name(), cols - 8, t->text);
    y += 20;
    uint64_t secs = sys_uptime_ms() / 1000;
    gfx_text(s, x, y, "Uptime", t->text_dim);
    ksnprintf(line, sizeof(line), "%luh %02lum %02lus", secs / 3600,
              secs / 60 % 60, secs % 60);
    gfx_text(s, x + 64, y, line, t->text);
    y += 26;

    struct sys_meminfo m;
    sys_meminfo(&m);
    uint64_t used = m.phys_total_kb - m.phys_free_kb;
    ksnprintf(line, sizeof(line), "Physical memory: %lu of %lu MiB in use",
              used / 1024, m.phys_total_kb / 1024);
    gfx_text(s, x, y, line, t->text);
    bar(s, (struct rect){x, y + 18, c.w - 24, 10}, used, m.phys_total_kb);
    y += 36;
    ksnprintf(line, sizeof(line), "Kernel heap: %lu of %lu KiB in use",
              m.heap_used_kb, m.heap_total_kb);
    gfx_text(s, x, y, line, t->text);
    bar(s, (struct rect){x, y + 18, c.w - 24, 10}, m.heap_used_kb,
        m.heap_total_kb);
    y += 38;

    struct sys_input_stats in;
    sys_input_stats(&in);
    ksnprintf(line, sizeof(line), "Input: %lu key, %lu mouse, %lu dropped",
              in.key_events, in.mouse_events, in.dropped_events);
    gfx_text(s, x, y, line, t->text);
    y += 22;
    gfx_text(s, x, y, "Processes and storage: not implemented yet", t->text_dim);
    y += 24;

    gfx_text(s, x, y, "Kernel log", t->text_dim);
    y += 18;
    int rows = (c.y + c.h - y - 4) / CHAR_H;
    int total = log_count();
    for (int i = total > rows ? total - rows : 0; i < total && rows > 0;
         i++, y += CHAR_H)
        gfx_text_n(s, x, y, log_line(i), cols, t->text);
}

static bool monitor_tick(struct window *w, uint64_t ms)
{
    struct monitor *m = w->state;
    if (ms < m->next_ms)
        return false;
    m->next_ms = ms + 1000;
    return true;
}

const struct app_info app_monitor = {
    .name = "System Monitor",
    .w = 440, .h = 420, .min_w = 360, .min_h = 240,
    .state_size = sizeof(struct monitor),
    .ops = {.paint = monitor_paint, .tick = monitor_tick},
};
