/*
 * Host tests: the kernel's hardware-independent sources, compiled for Linux
 * with AddressSanitizer and UBSan. Desktop tests feed raw PS/2 bytes through
 * the real decoders, the real queue and the real desktop.
 *
 * Passing here says nothing about booting or about the hardware code.
 */
#include <stdio.h>
#include <stdlib.h>

#include "apps.h"
#include "bootinfo.h"
#include "compositor.h"
#include "desktop.h"
#include "input.h"
#include "mem.h"
#include "theme.h"

extern uint64_t mock_ms;
extern int mock_reboots, mock_shutdowns, mock_live_allocs;
extern bool mock_alloc_fails;

static int checks, failed;
static const char *group;

#define CHECK(cond)                                                       \
    do {                                                                  \
        checks++;                                                         \
        if (!(cond)) {                                                    \
            failed++;                                                     \
            printf("  FAIL [%s] line %d: %s\n", group, __LINE__, #cond);  \
        }                                                                 \
    } while (0)

static void begin(const char *name)
{
    group = name;
    printf("- %s\n", name);
}

/* ---- library and memory -------------------------------------------------- */

static void test_printf(void)
{
    begin("formatting");
    char b[64];
    ksnprintf(b, sizeof(b), "%d %u %x %X", -42, 42u, 0xbeefu, 0xbeefu);
    CHECK(!strcmp(b, "-42 42 beef BEEF"));
    ksnprintf(b, sizeof(b), "[%5d][%-5d][%05d]", 42, 42, -42);
    CHECK(!strcmp(b, "[   42][42   ][-0042]"));
    ksnprintf(b, sizeof(b), "%lu %ld", 18446744073709551615UL,
              (long)INT64_MIN);
    CHECK(!strcmp(b, "18446744073709551615 -9223372036854775808"));
    ksnprintf(b, sizeof(b), "%s %c %% %p", "ok", 'z', (void *)0x1000);
    CHECK(!strcmp(b, "ok z % 0x1000"));
    int n = ksnprintf(b, 5, "%s", "truncated");
    CHECK(n == 9 && !strcmp(b, "trun"));
}

static void test_log(void)
{
    begin("log ring");
    for (int i = 0; i < LOG_LINES + 5; i++)
        klog("line %d", i);
    CHECK(log_count() == LOG_LINES);
    CHECK(!strcmp(log_line(0), "line 5"));
    CHECK(!strcmp(log_line(LOG_LINES - 1), "line 68"));
    CHECK(!strcmp(log_line(LOG_LINES), ""));
}

static void test_pmm(void)
{
    begin("physical page allocator");
    pmm_init();
    CHECK(pmm_alloc_pages(1) == 0);
    pmm_add_region(0, 64 * PAGE_SIZE); /* page 0 must stay unused */
    CHECK(pmm_total_count() == 63);
    pmm_add_region(0x1000, PAGE_SIZE); /* duplicate region */
    CHECK(pmm_total_count() == 63);
    pmm_reserve(0x1000, 3 * PAGE_SIZE + 1); /* rounds outwards: 4 pages */
    CHECK(pmm_free_count() == 59);

    uint64_t a = pmm_alloc_pages(1), b = pmm_alloc_pages(4);
    CHECK(a == 5 * PAGE_SIZE && b == 6 * PAGE_SIZE);
    CHECK(pmm_free_count() == 54);
    CHECK(pmm_free_pages(a, 1));
    CHECK(!pmm_free_pages(a, 1));         /* double free */
    CHECK(!pmm_free_pages(0x1000, 1));    /* reserved */
    CHECK(!pmm_free_pages(b + 1, 1));     /* unaligned */
    CHECK(!pmm_free_pages(1 << 30, 1));   /* not RAM */
    CHECK(pmm_free_pages(b, 4));
    CHECK(pmm_free_count() == 59);

    uint64_t all = 0;
    while (pmm_alloc_pages(1))
        all++;
    CHECK(all == 59 && pmm_free_count() == 0);
    /* fragmentation: two free pages that are not neighbours */
    CHECK(pmm_free_pages(10 * PAGE_SIZE, 1));
    CHECK(pmm_free_pages(20 * PAGE_SIZE, 1));
    CHECK(pmm_alloc_pages(2) == 0);
    CHECK(pmm_alloc_pages(1) == 10 * PAGE_SIZE);
}

static void test_heap(void)
{
    begin("kernel heap");
    static uint8_t arena[1 << 16] __attribute__((aligned(16)));
    heap_init(arena, sizeof(arena));
    struct heap_stats empty, s;
    heap_get_stats(&empty);
    CHECK(heap_check() && empty.blocks == 1);
    CHECK(!kmalloc(0) && !kmalloc(1 << 20) && !kmalloc(SIZE_MAX - 4));

    void *a = kmalloc(1), *b = kmalloc(100), *c = kmalloc(1000);
    CHECK(a && b && c);
    CHECK(!((uintptr_t)a % 16) && !((uintptr_t)b % 16));
    CHECK(kfree(b));
    CHECK(!kfree(b)); /* double free */
    CHECK(!kfree((uint8_t *)a + 16));
    CHECK(kfree(a) && kfree(c));
    heap_get_stats(&s);
    CHECK(s.blocks == 1 && s.used == 0 && s.largest_free == empty.largest_free);

    uint8_t *z = kzalloc(64);
    CHECK(z && z[0] == 0 && z[63] == 0);
    kfree(z);

    /* random allocate/free, verifying contents are never disturbed */
    uint8_t *p[64] = {0};
    size_t len[64];
    uint32_t seed = 12345;
    bool intact = true;
    for (int step = 0; step < 20000; step++) {
        seed = seed * 1103515245u + 12345u;
        int i = (seed >> 16) % 64;
        if (p[i]) {
            for (size_t k = 0; k < len[i]; k++)
                intact = intact && p[i][k] == (uint8_t)i;
            intact = intact && kfree(p[i]);
            p[i] = NULL;
        } else {
            len[i] = 1 + (seed >> 8) % 2000;
            p[i] = kmalloc(len[i]);
            if (p[i])
                memset(p[i], i, len[i]);
        }
        if (step % 500 == 0)
            intact = intact && heap_check();
    }
    CHECK(intact);
    for (int i = 0; i < 64; i++)
        kfree(p[i]);
    heap_get_stats(&s);
    CHECK(heap_check() && s.blocks == 1);
}

static void put32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }
static void put64(uint8_t *p, uint64_t v) { memcpy(p, &v, 8); }

static void test_bootinfo(void)
{
    begin("Multiboot2 parser");
    uint8_t info[160] = {0};
    uint8_t *t = info + 8;
    put32(t, 6); /* memory map, 2 entries of 24 bytes */
    put32(t + 4, 16 + 48);
    put32(t + 8, 24);
    put64(t + 16, 0);
    put64(t + 24, 0x9FC00);
    put32(t + 32, 1);
    put64(t + 40, 0x100000);
    put64(t + 48, 0x1FF00000);
    put32(t + 56, 1);
    t += 64;
    put32(t, 8); /* framebuffer */
    put32(t + 4, 38);
    put64(t + 8, 0xFD000000);
    put32(t + 16, 4096);
    put32(t + 20, 1024);
    put32(t + 24, 768);
    t[28] = 32;
    t[29] = 1;
    t[32] = 16;
    t[33] = 8;
    t += 40;
    put32(t, 0);
    put32(t + 4, 8);
    put32(info, (uint32_t)(t + 8 - info));

    struct boot_info bi;
    CHECK(mb2_parse(info, &bi));
    CHECK(bi.region_count == 2 && bi.regions[1].base == 0x100000);
    CHECK(bi.regions[1].length == 0x1FF00000 && bi.regions[1].type == 1);
    CHECK(bi.fb_addr == 0xFD000000 && bi.fb_pitch == 4096);
    CHECK(bi.fb_width == 1024 && bi.fb_height == 768 && bi.fb_bpp == 32);
    CHECK(bi.fb_red_pos == 16);
    put32(info + 12, 100000); /* tag larger than the structure */
    CHECK(!mb2_parse(info, &bi));
    put32(info, 4);
    CHECK(!mb2_parse(info, &bi));
}

/* ---- input --------------------------------------------------------------- */

static void test_keyboard(void)
{
    begin("keyboard decoder");
    struct kbd_state k = {0};
    struct input_event e;
    CHECK(kbd_decode(&k, 0x1E, &e) && e.pressed && e.ch == 'a' && !e.repeat);
    CHECK(kbd_decode(&k, 0x1E, &e) && e.repeat);
    CHECK(kbd_decode(&k, 0x9E, &e) && !e.pressed && e.ch == 0);
    CHECK(kbd_decode(&k, 0x2A, &e) && (e.mods & MOD_SHIFT));
    CHECK(kbd_decode(&k, 0x02, &e) && e.ch == '!');
    CHECK(kbd_decode(&k, 0xAA, &e) && !(e.mods & MOD_SHIFT));
    CHECK(kbd_decode(&k, 0x3A, &e) && (e.mods & MOD_CAPS));
    CHECK(kbd_decode(&k, 0x10, &e) && e.ch == 'Q');
    CHECK(kbd_decode(&k, 0x02, &e) && e.ch == '1'); /* caps: letters only */
    CHECK(!kbd_decode(&k, 0xE0, &e));
    CHECK(kbd_decode(&k, 0x48, &e) && e.key == KEY_UP && e.ch == 0);
    CHECK(!kbd_decode(&k, 0xE0, &e) && !kbd_decode(&k, 0x2A, &e));
    CHECK(!kbd_decode(&k, 0xFA, &e)); /* controller ACK */
    CHECK(!kbd_decode(&k, 0xE1, &e) && !kbd_decode(&k, 0x1D, &e) &&
          !kbd_decode(&k, 0x45, &e));
    CHECK(kbd_decode(&k, 0x1D, &e) && (e.mods & MOD_CTRL));
    CHECK(kbd_decode(&k, 0x9D, &e) && !(e.mods & MOD_CTRL));
}

static void test_mouse(void)
{
    begin("mouse decoder");
    struct mouse_state m = {0};
    struct input_event e;
    CHECK(!mouse_decode(&m, 0x09, &e) && !mouse_decode(&m, 5, &e));
    CHECK(mouse_decode(&m, 3, &e));
    CHECK(e.dx == 5 && e.dy == -3 && e.buttons == MOUSE_LEFT);
    mouse_decode(&m, 0x3A, &e); /* both signs, right button */
    mouse_decode(&m, 0xFB, &e);
    CHECK(mouse_decode(&m, 0xFE, &e));
    CHECK(e.dx == -5 && e.dy == 2 && e.buttons == MOUSE_RIGHT);
    CHECK(!mouse_decode(&m, 0x00, &e)); /* out of sync byte is skipped */
    CHECK(m.have == 0);
    m.wheel = true;
    mouse_decode(&m, 0x08, &e);
    mouse_decode(&m, 0, &e);
    CHECK(!mouse_decode(&m, 0, &e));
    CHECK(mouse_decode(&m, 0xFF, &e) && e.wheel == -1);
}

static void test_queue(void)
{
    begin("event queue");
    struct input_event e = {0}, out;
    CHECK(evq_empty() && !evq_pop(&out));
    for (int i = 0; i < EVQ_SIZE - 1; i++) {
        e.dx = (int16_t)i;
        CHECK(evq_push(&e));
    }
    CHECK(!evq_push(&e) && evq_dropped() == 1);
    CHECK(evq_pop(&out) && out.dx == 0);
    while (evq_pop(&out))
        ;
    CHECK(out.dx == EVQ_SIZE - 2 && evq_empty());
}

static void test_damage(void)
{
    begin("damage tracking");
    struct rect r[DAMAGE_MAX];
    damage_init(100, 100);
    damage_add((struct rect){-10, -10, 20, 20});
    CHECK(damage_take(r) == 1 && r[0].x == 0 && r[0].w == 10);
    damage_add((struct rect){0, 0, 10, 10});
    damage_add((struct rect){50, 50, 10, 10});
    damage_add((struct rect){5, 5, 50, 50}); /* bridges both */
    CHECK(damage_take(r) == 1 && r[0].w == 60 && r[0].h == 60);
    for (int i = 0; i < 40; i++)
        damage_add((struct rect){(i % 10) * 10, (i / 10) * 10, 2, 2});
    int n = damage_take(r);
    CHECK(n >= 1 && n <= DAMAGE_MAX);
    CHECK(damage_take(r) == 0);
}

/* ---- desktop, driven through raw device bytes ---------------------------- */

#define SW 1024
#define SH 768

static uint32_t *back_px, *wall_px, *screen_px;
static struct kbd_state kbd;
static struct mouse_state mice;
static uint8_t buttons;

static void present(struct rect r)
{
    for (int y = r.y; y < r.y + r.h; y++)
        memcpy(screen_px + y * SW + r.x, back_px + y * SW + r.x,
               (size_t)r.w * 4);
}

static void pump(void) /* same order as the kernel's main loop */
{
    struct input_event e;
    while (evq_pop(&e)) {
        desktop_tick(mock_ms);
        desktop_event(&e);
    }
    desktop_tick(mock_ms);
    desktop_compose(present);
}

static void send_key_byte(uint8_t b)
{
    struct input_event e;
    if (kbd_decode(&kbd, b, &e))
        evq_push(&e);
    pump();
}

static void tap(uint8_t scancode)
{
    send_key_byte(scancode);
    send_key_byte(scancode | 0x80);
}

static void type(const char *text)
{
    static const char *const rows[] = {"1234567890-=", "qwertyuiop[]",
                                       "asdfghjkl;'", "zxcvbnm,./"};
    static const uint8_t first[] = {0x02, 0x10, 0x1E, 0x2C};
    for (; *text; text++) {
        if (*text == ' ')
            tap(0x39);
        else if (*text == '\n')
            tap(0x1C);
        else if (*text == '*' || *text == '+') { /* shifted keys */
            send_key_byte(0x2A);
            tap(*text == '*' ? 0x09 : 0x0D);
            send_key_byte(0xAA);
        }
        else
            for (int r = 0; r < 4; r++) {
                const char *at = strchr(rows[r], *text);
                if (at)
                    tap((uint8_t)(first[r] + (at - rows[r])));
            }
    }
}

static void packet(int dx, int dy)
{
    struct input_event e;
    int wire_y = -dy;
    uint8_t flags = 0x08 | buttons | (dx < 0 ? 0x10 : 0) |
                    (wire_y < 0 ? 0x20 : 0);
    mouse_decode(&mice, flags, &e);
    mouse_decode(&mice, (uint8_t)dx, &e);
    if (mouse_decode(&mice, (uint8_t)wire_y, &e))
        evq_push(&e);
    pump();
}

static void move_to(int x, int y)
{
    int cx, cy;
    for (int guard = 0; guard < 100; guard++) {
        desktop_pointer(&cx, &cy);
        if (cx == x && cy == y)
            return;
        int dx = x - cx, dy = y - cy;
        dx = dx > 100 ? 100 : dx < -100 ? -100 : dx;
        dy = dy > 100 ? 100 : dy < -100 ? -100 : dy;
        packet(dx, dy);
    }
}

static void press(uint8_t b)
{
    mock_ms += 1000; /* separate clicks so they are not double clicks */
    buttons |= b;
    packet(0, 0);
}

static void release(uint8_t b)
{
    buttons &= ~b;
    packet(0, 0);
}

static void click(int x, int y)
{
    move_to(x, y);
    press(MOUSE_LEFT);
    release(MOUSE_LEFT);
}

static void drag(int x0, int y0, int x1, int y1)
{
    move_to(x0, y0);
    press(MOUSE_LEFT);
    move_to(x1, y1);
    release(MOUSE_LEFT);
}

static struct window *find(const char *title)
{
    for (int i = 0; i < WM_MAX_WINDOWS; i++)
        if (wm_slot(i) && !strcmp(wm_slot(i)->title, title))
            return wm_slot(i);
    return NULL;
}

static bool terminal_shows(const struct window *w, const char *text)
{
    for (int i = 0; i < terminal_line_count(w); i++)
        if (strstr(terminal_line(w, i), text))
            return true;
    return false;
}

static void screenshot(const char *name)
{
    char path[128];
    snprintf(path, sizeof(path), "build/screenshots/%s.ppm", name);
    FILE *f = fopen(path, "wb");
    if (!f)
        return;
    fprintf(f, "P6\n%d %d\n255\n", SW, SH);
    for (int i = 0; i < SW * SH; i++) {
        uint32_t c = screen_px[i];
        unsigned char rgb[3] = {c >> 16, c >> 8, c};
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

static void close_all(void)
{
    for (int i = 0; i < WM_MAX_WINDOWS; i++)
        wm_close(wm_slot(i));
    pump();
}

static void fresh_desktop(void)
{
    close_all();
    memset(&kbd, 0, sizeof(kbd));
    memset(&mice, 0, sizeof(mice));
    buttons = 0;
    desktop_init(back_px, wall_px, SW, SH);
    pump();
}

/* Title-bar button centres: 0 = minimise, 1 = maximise, 2 = close */
static void click_title_button(struct window *w, int which)
{
    int x = w->frame.x + w->frame.w - (3 - which) * WM_BUTTON_W +
            WM_BUTTON_W / 2;
    click(x, w->frame.y + WM_TITLE_H / 2);
}

static void test_window_manager(void)
{
    begin("window manager with real mouse packets");
    fresh_desktop();

    move_to(0, 0);
    int x, y;
    packet(-100, -100);
    desktop_pointer(&x, &y);
    CHECK(x == 0 && y == 0); /* clamped to the screen */

    struct window *a = desktop_open(APP_TERMINAL);
    pump();
    CHECK(a && a->frame.x == 120 && a->frame.y == 60 && wm_focused() == a);

    drag(320, 74, 420, 124);
    CHECK(a->frame.x == 220 && a->frame.y == 110);

    int w0 = a->frame.w, h0 = a->frame.h;
    drag(a->frame.x + w0 - 3, a->frame.y + h0 - 3, a->frame.x + w0 + 37,
         a->frame.y + h0 + 27);
    CHECK(a->frame.w == w0 + 40 && a->frame.h == h0 + 30);

    drag(a->frame.x + 2, a->frame.y + 200, a->frame.x + 900, a->frame.y + 200);
    CHECK(a->frame.w == a->min_w); /* left edge respects the minimum */

    struct rect before = a->frame;
    click_title_button(a, 1);
    CHECK(a->maximized && a->frame.w == SW && a->frame.h == SH - TASKBAR_H);
    click_title_button(a, 1);
    CHECK(!a->maximized && !memcmp(&a->frame, &before, sizeof(before)));

    /* double click on the title bar */
    move_to(a->frame.x + 40, a->frame.y + 10);
    press(MOUSE_LEFT);
    release(MOUSE_LEFT);
    buttons = MOUSE_LEFT;
    packet(0, 0);
    release(MOUSE_LEFT);
    CHECK(a->maximized);
    /* dragging a maximised window restores it */
    drag(500, 10, 520, 90);
    CHECK(!a->maximized && a->frame.w == before.w && a->frame.y == 80);

    /* pressing a button and sliding off must not activate it */
    move_to(a->frame.x + a->frame.w - 17, a->frame.y + 14);
    press(MOUSE_LEFT);
    move_to(900, 600);
    release(MOUSE_LEFT);
    CHECK(find("Terminal") == a);

    struct window *b = desktop_open(APP_CALCULATOR);
    pump();
    CHECK(b && wm_focused() == b);
    /* a point of the terminal that the calculator does not cover */
    int free_x = a->frame.x + a->frame.w - 40, free_y = a->frame.y + 100;
    CHECK(!rect_contains(b->frame, free_x, free_y));
    click(free_x, free_y);
    CHECK(wm_focused() == a);

    send_key_byte(0x38); /* Alt down */
    tap(0x0F);           /* Tab */
    send_key_byte(0xB8);
    CHECK(wm_focused() == b);

    click_title_button(b, 0);
    CHECK(b->minimized && wm_focused() == a);
    /* taskbar buttons are in slot order: b is the second */
    click(60 + 154 + 40, SH - 20);
    CHECK(!b->minimized && wm_focused() == b);
    click(60 + 154 + 40, SH - 20);
    CHECK(b->minimized);

    /* title bar cannot be lost off screen */
    drag(a->frame.x + 30, a->frame.y + 10, 0, 767);
    CHECK(a->frame.y <= SH - TASKBAR_H - WM_TITLE_H);
    CHECK(a->frame.x + a->frame.w >= 80);

    int allocs = mock_live_allocs;
    wm_focus(a);
    pump();
    send_key_byte(0x1D); /* Ctrl+W */
    tap(0x11);
    send_key_byte(0x9D);
    CHECK(!find("Terminal") && mock_live_allocs == allocs - 1);

    wm_focus(b);
    pump();
    click_title_button(b, 2);
    CHECK(!find("Calculator") && !wm_focused() && mock_live_allocs == 0);

    for (int i = 0; i < WM_MAX_WINDOWS; i++)
        CHECK(desktop_open(APP_CALCULATOR));
    CHECK(!desktop_open(APP_CALCULATOR));
    CHECK(mock_live_allocs == WM_MAX_WINDOWS); /* no leak on failure */
    close_all();
    mock_alloc_fails = true;
    CHECK(!desktop_open(APP_TERMINAL));
    mock_alloc_fails = false;
    CHECK(mock_live_allocs == 0);
}

static void test_desktop(void)
{
    begin("start menu, icons, context menu, dialogs");
    fresh_desktop();
    screenshot("01-desktop");

    click(28, SH - 20);
    CHECK(desktop_start_open());
    screenshot("02-start-menu");
    type("term");
    type("\n");
    CHECK(!desktop_start_open() && find("Terminal"));

    send_key_byte(0xE0); /* Super key */
    send_key_byte(0x5B);
    CHECK(desktop_start_open());
    tap(0x01); /* Esc */
    CHECK(!desktop_start_open());
    close_all();

    /* double click the Calculator icon (third one) */
    move_to(50, 12 + 2 * 82 + 30);
    mock_ms += 1000;
    buttons = MOUSE_LEFT;
    packet(0, 0);
    release(MOUSE_LEFT);
    CHECK(!find("Calculator")); /* one click only selects */
    buttons = MOUSE_LEFT;
    packet(0, 0);
    release(MOUSE_LEFT);
    CHECK(find("Calculator"));
    close_all();

    drag(50, 40, 500, 300); /* move the Terminal icon */
    move_to(500, 300);
    mock_ms += 1000;
    for (int i = 0; i < 2; i++) {
        buttons = MOUSE_LEFT;
        packet(0, 0);
        release(MOUSE_LEFT);
    }
    CHECK(find("Terminal"));
    close_all();

    move_to(600, 300);
    press(MOUSE_RIGHT);
    release(MOUSE_RIGHT);
    CHECK(desktop_context_open());
    bool was_light = theme_is_light();
    click(600 + 40, 300 + 4 + 3 * 26 + 13); /* "Toggle theme" */
    CHECK(!desktop_context_open() && theme_is_light() != was_light);

    desktop_ask_power(false);
    pump();
    CHECK(desktop_dialog_open());
    tap(0x01);
    CHECK(!desktop_dialog_open() && mock_shutdowns == 0);
    desktop_ask_power(false);
    pump();
    tap(0x1C);
    CHECK(mock_shutdowns == 1);
    click(28, SH - 20);
    click(80, SH - TASKBAR_H - 4 - 40 + 15); /* Restart in the start menu */
    CHECK(desktop_dialog_open());
    click(SW / 2 - 160 + 105, SH / 2 - 65 + 95); /* OK */
    CHECK(mock_reboots == 1);
}

static void test_apps(void)
{
    begin("applications");
    fresh_desktop();

    struct window *t = desktop_open(APP_TERMINAL);
    pump();
    type("ver; echo hello world\n");
    CHECK(terminal_shows(t, OS_NAME " " OS_VERSION));
    CHECK(terminal_shows(t, "hello world"));
    type("bogus\n");
    CHECK(terminal_shows(t, "bogus: unknown command"));
    type("mem\n");
    CHECK(terminal_shows(t, "physical: 498000 KiB free"));
    type("clear\n");
    CHECK(terminal_line_count(t) == 0);
    send_key_byte(0xE0); /* Up: recall "clear" */
    send_key_byte(0x48);
    type("\n");
    CHECK(terminal_line_count(t) == 0);
    for (int i = 0; i < 80; i++)
        type("help\n");
    CHECK(terminal_line_count(t) == 200); /* scrollback is capped */
    type("clear\nhelp\n");
    screenshot("03-terminal");
    type("open calculator\n");
    CHECK(find("Calculator"));
    wm_focus(t);
    pump();
    type("exit\n");
    CHECK(!find("Terminal"));
    close_all();

    struct window *c = desktop_open(APP_CALCULATOR);
    pump();
    /* click 7, *, 6, = on the on-screen buttons */
    struct rect r = wm_content(c);
    int bw = (r.w - 8) / 4, bh = (r.h - 56) / 5;
#define KEY_AT(row, col) \
    click(r.x + 4 + (col)*bw + bw / 2, r.y + 52 + (row)*bh + bh / 2)
    KEY_AT(1, 0);
    KEY_AT(1, 3);
    KEY_AT(2, 2);
    KEY_AT(4, 3);
#undef KEY_AT
    CHECK(!strcmp(calculator_display(c), "42"));
    type("c8/0=");
    CHECK(!strcmp(calculator_display(c), "Error"));
    type("c100-1=");
    CHECK(!strcmp(calculator_display(c), "99"));
    type("c999999999999999999999999");
    CHECK(strlen(calculator_display(c)) <= 19); /* no overflow */
    type("c12");
    tap(0x1C);
    CHECK(!strcmp(calculator_display(c), "12"));

    struct window *s = desktop_open(APP_SETTINGS);
    pump();
    struct rect sc = wm_content(s);
    click(sc.x + 120 + 88 + 40, sc.y + 14 + 14); /* Light */
    CHECK(theme_is_light());
    click(sc.x + 120 + 2 * 88 + 40, sc.y + 14 + 40 + 14); /* Blue */
    CHECK(theme_accent() == 2);
    click(sc.x + 120 + 88 + 40, sc.y + 14 + 80 + 14); /* mouse 2x */
    CHECK(desktop_settings()->mouse_speed == 2);
    int x0, y0, x1, y1;
    desktop_pointer(&x0, &y0);
    packet(5, 5);
    desktop_pointer(&x1, &y1);
    CHECK(x1 - x0 == 10 && y1 - y0 == 10);
    desktop_settings()->mouse_speed = 1;

    close_all();
    theme_set(false, 0);
    desktop_theme_changed();
    desktop_open(APP_MONITOR);
    desktop_open(APP_ABOUT);
    desktop_open(APP_SETTINGS);
    struct window *calc = desktop_open(APP_CALCULATOR);
    pump();
    wm_focus(calc);
    type("1234*5678=");
    CHECK(!strcmp(calculator_display(calc), "7006652"));
    mock_ms += 2000;
    pump();
    screenshot("04-several-windows");
}

/* After any sequence of partial redraws the screen must equal a full redraw. */
static void test_redraw_consistency(void)
{
    begin("partial redraw matches full redraw");
    fresh_desktop();
    uint32_t seed = 7;
    uint32_t *snapshot = malloc((size_t)SW * SH * 4);
    int mismatches = 0;
    for (int step = 0; step < 1500; step++) {
        seed = seed * 1103515245u + 12345u;
        unsigned pick = (seed >> 16) % 100;
        int rx = (int)((seed >> 3) % SW), ry = (int)((seed >> 11) % SH);
        if (pick < 35)
            move_to(rx, ry);
        else if (pick < 55)
            click(rx, ry);
        else if (pick < 68)
            drag(rx, ry, (ry * 7) % SW, (rx * 3) % SH);
        else if (pick < 73) {
            move_to(rx, ry);
            press(MOUSE_RIGHT);
            release(MOUSE_RIGHT);
        } else if (pick < 80 && wm_focused()) {
            struct window *w = wm_focused();
            click_title_button(w, (int)(seed % 3));
        } else if (pick < 86)
            type("help\n");
        else if (pick < 90)
            tap(0x01);
        else if (pick < 93) {
            send_key_byte(0x1D);
            tap(0x01); /* Ctrl+Esc */
            send_key_byte(0x9D);
        } else if (pick < 96)
            desktop_open((enum app_id)(seed % APP_COUNT));
        else {
            mock_ms += 7000;
            pump();
        }
        pump();
        if (step % 25 == 0) {
            mock_ms += 1000; /* let once-a-second widgets refresh first */
            pump();
            memcpy(snapshot, screen_px, (size_t)SW * SH * 4);
            damage_all();
            pump();
            if (memcmp(snapshot, screen_px, (size_t)SW * SH * 4)) {
                int x0 = SW, y0 = SH, x1 = 0, y1 = 0;
                for (int i = 0; i < SW * SH; i++)
                    if (snapshot[i] != screen_px[i]) {
                        int x = i % SW, y = i / SW;
                        x0 = x < x0 ? x : x0;
                        y0 = y < y0 ? y : y0;
                        x1 = x > x1 ? x : x1;
                        y1 = y > y1 ? y : y1;
                    }
                if (!mismatches)
                    printf("  first mismatch at step %d: x %d..%d y %d..%d\n",
                           step, x0, x1, y0, y1);
                mismatches++;
            }
        }
    }
    CHECK(mismatches == 0);
    free(snapshot);
    close_all();
    CHECK(mock_live_allocs == 0);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    test_printf();
    test_log();
    test_pmm();
    test_heap();
    test_bootinfo();
    test_keyboard();
    test_mouse();
    test_queue();
    test_damage();

    back_px = malloc((size_t)SW * SH * 4);
    wall_px = malloc((size_t)SW * SH * 4);
    screen_px = malloc((size_t)SW * SH * 4);
    desktop_init(back_px, wall_px, SW, SH);
    test_window_manager();
    test_desktop();
    test_apps();
    test_redraw_consistency();
    free(back_px);
    free(wall_px);
    free(screen_px);

    printf("%d checks, %d failed\n", checks, failed);
    return failed ? 1 : 0;
}
