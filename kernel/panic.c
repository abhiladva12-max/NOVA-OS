/* Fatal errors: report on serial and on screen, then halt. */
#include "arch.h"
#include "gfx.h"

static struct surface screen;
static bool have_screen;

void panic_set_framebuffer(void *fb, uint32_t width, uint32_t height,
                           uint32_t pitch, uint8_t bpp)
{
    if (bpp != 32)
        return;
    gfx_surface(&screen, fb, (int)width, (int)height, (int)(pitch / 4));
    have_screen = true;
}

static void halt_forever(void) __attribute__((noreturn));
static void halt_forever(void)
{
    for (;;)
        __asm__ volatile("cli; hlt");
}

void halt_with_message(const char *msg)
{
    cli();
    if (have_screen) {
        struct rect all = {0, 0, screen.w, screen.h};
        gfx_fill(&screen, all, 0x000000);
        gfx_text_center(&screen, all, msg, 0xE6EDF7);
    }
    halt_forever();
}

void panic(const char *fmt, ...)
{
    static bool panicking;
    cli();
    if (panicking)
        halt_forever();
    panicking = true;

    char msg[200];
    va_list ap;
    va_start(ap, fmt);
    kvsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);
    serial_log_line("PANIC:");
    serial_log_line(msg);

    if (have_screen) {
        gfx_fill(&screen, (struct rect){0, 0, screen.w, screen.h}, 0x5A1620);
        gfx_text_scaled(&screen, 32, 32, "KERNEL PANIC", 0xFFFFFF, 2);
        int cols = (screen.w - 64) / CHAR_W;
        int len = (int)strlen(msg);
        for (int i = 0, y = 80; i < len && cols > 0; i += cols, y += CHAR_H)
            gfx_text_n(&screen, 32, y, msg + i, cols, 0xFFFFFF);
        gfx_text(&screen, 32, 160, "The system is halted. Reset to continue.",
                 0xFFC9C9);
    }
    halt_forever();
}
