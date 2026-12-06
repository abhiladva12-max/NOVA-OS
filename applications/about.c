#include "desktop.h"
#include "theme.h"

static void about_paint(struct window *w, struct surface *s, struct rect c)
{
    (void)w;
    static const char *const text[] = {
        "Version " OS_VERSION " (early foundation)",
        "",
        "Own x86-64 kernel, written in C",
        "and assembly. Booted with GRUB.",
        "",
        "Not implemented yet: filesystem,",
        "disks, processes, networking,",
        "user accounts and security.",
        "All apps run inside the kernel.",
        "",
        "Super or Ctrl+Esc   start menu",
        "Alt+Tab / Ctrl+Tab  switch window",
        "Alt+F4 / Ctrl+W     close window",
    };
    const struct theme *t = theme();
    gfx_text_scaled(s, c.x + 14, c.y + 10, OS_NAME, t->accent, 2);
    for (unsigned i = 0; i < sizeof(text) / sizeof(text[0]); i++)
        gfx_text(s, c.x + 14, c.y + 50 + (int)i * CHAR_H, text[i], t->text);
}

const struct app_info app_about = {
    .name = "About",
    .w = 300, .h = 300, .min_w = 300, .min_h = 300,
    .ops = {.paint = about_paint},
};
