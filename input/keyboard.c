/* Scancode set 1 decoder with a US layout. */
#include "input.h"

static const char plain[0x3A] = {
    0,   27,   '1',  '2', '3',  '4', '5', '6',  '7', '8', '9', '0',
    '-', '=',  '\b', '\t', 'q', 'w', 'e', 'r',  't', 'y', 'u', 'i',
    'o', 'p',  '[',  ']', '\n', 0,   'a', 's',  'd', 'f', 'g', 'h',
    'j', 'k',  'l',  ';', '\'', '`', 0,   '\\', 'z', 'x', 'c', 'v',
    'b', 'n',  'm',  ',', '.',  '/', 0,   '*',  0,   ' ',
};

static const char shifted[0x3A] = {
    0,   27,  '!',  '@',  '#',  '$', '%', '^', '&', '*', '(', ')',
    '_', '+', '\b', '\t', 'Q',  'W', 'E', 'R', 'T', 'Y', 'U', 'I',
    'O', 'P', '{',  '}',  '\n', 0,   'A', 'S', 'D', 'F', 'G', 'H',
    'J', 'K', 'L',  ':',  '"',  '~', 0,   '|', 'Z', 'X', 'C', 'V',
    'B', 'N', 'M',  '<',  '>',  '?', 0,   '*', 0,   ' ',
};

/* keypad 0x47..0x53, treated as if Num Lock is on */
static const char keypad[] = "789-456+1230.";

static bool is_down(const struct kbd_state *s, uint8_t code)
{
    return s->down[code / 8] & (1u << (code % 8));
}

static uint8_t modifiers(const struct kbd_state *s)
{
    uint8_t m = s->caps ? MOD_CAPS : 0;
    if (is_down(s, 0x2A) || is_down(s, 0x36))
        m |= MOD_SHIFT;
    if (is_down(s, 0x1D) || is_down(s, 0x9D))
        m |= MOD_CTRL;
    if (is_down(s, 0x38) || is_down(s, 0xB8))
        m |= MOD_ALT;
    if (is_down(s, 0xDB) || is_down(s, 0xDC))
        m |= MOD_SUPER;
    return m;
}

static char translate(uint8_t code, uint8_t mods)
{
    if (code == 0x9C)
        return '\n'; /* keypad Enter */
    if (code == 0xB5)
        return '/'; /* keypad divide */
    if (code >= 0x47 && code <= 0x53)
        return keypad[code - 0x47];
    if (code >= sizeof(plain))
        return 0;

    bool shift = mods & MOD_SHIFT;
    bool letter = plain[code] >= 'a' && plain[code] <= 'z';
    if (letter && (mods & MOD_CAPS))
        shift = !shift;
    return shift ? shifted[code] : plain[code];
}

bool kbd_decode(struct kbd_state *s, uint8_t byte, struct input_event *out)
{
    if (s->skip) {
        s->skip--;
        return false;
    }
    if (byte == 0xE0) {
        s->extended = true;
        return false;
    }
    if (byte == 0xE1) { /* Pause key: E1 1D 45 E1 9D C5 */
        s->skip = 2;
        return false;
    }
    if (byte == 0x00 || byte == 0xFA || byte == 0xFE || byte == 0xFF) {
        s->extended = false; /* controller replies, not keys */
        return false;
    }

    bool pressed = !(byte & 0x80);
    uint8_t code = byte & 0x7F;
    if (s->extended) {
        s->extended = false;
        if (code == 0x2A || code == 0x36)
            return false; /* fake shift sent around some keys */
        code |= 0x80;
    }

    bool was_down = is_down(s, code);
    if (pressed)
        s->down[code / 8] |= 1u << (code % 8);
    else
        s->down[code / 8] &= ~(1u << (code % 8));
    if (code == KEY_CAPSLOCK && pressed && !was_down)
        s->caps = !s->caps;

    memset(out, 0, sizeof(*out));
    out->type = INPUT_KEY;
    out->key = code;
    out->pressed = pressed;
    out->repeat = pressed && was_down;
    out->mods = modifiers(s);
    if (pressed)
        out->ch = translate(code, out->mods);
    return true;
}
