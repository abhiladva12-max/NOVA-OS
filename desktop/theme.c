#include "theme.h"

const char *const accent_names[ACCENT_COUNT] = {"Teal", "Cyan", "Blue"};
static const uint32_t accents[ACCENT_COUNT] = {0x14B8A6, 0x22D3EE, 0x4F8CFF};

static const struct theme dark = {
    .wall_top = 0x0B1830, .wall_bottom = 0x10283F,
    .panel = 0x111A2B, .panel_hi = 0x22304A,
    .window = 0x1A2233, .field = 0x0F1624,
    .text = 0xE6EDF7, .text_dim = 0x8D9BB3,
    .title_active = 0x25324B, .title_inactive = 0x1C2538,
    .border = 0x35445F,
};

static const struct theme light = {
    .wall_top = 0xC9DDF0, .wall_bottom = 0x8FB8D8,
    .panel = 0xEEF2F8, .panel_hi = 0xD5DEEC,
    .window = 0xF8FAFD, .field = 0xFFFFFF,
    .text = 0x172033, .text_dim = 0x5B6880,
    .title_active = 0xDCE5F2, .title_inactive = 0xECEFF5,
    .border = 0xA9B6CB,
};

static struct theme current;
static bool is_light, ready;
static int accent_index;

void theme_set(bool use_light, int accent)
{
    is_light = use_light;
    accent_index = (accent >= 0 && accent < ACCENT_COUNT) ? accent : 0;
    current = use_light ? light : dark;
    current.accent = accents[accent_index];
    current.accent_text = 0x06131A;
    ready = true;
}

const struct theme *theme(void)
{
    if (!ready)
        theme_set(false, 0);
    return &current;
}

bool theme_is_light(void) { return is_light; }
int theme_accent(void) { return accent_index; }
