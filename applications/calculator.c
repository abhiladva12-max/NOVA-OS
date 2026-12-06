/* Integer calculator (64-bit, with overflow and divide-by-zero checks). */
#include "desktop.h"
#include "theme.h"

#define GRID_ROWS 5
#define GRID_COLS 4

struct calculator {
    long long total, entry;
    char op;       /* pending operator, 0 = none */
    bool typing;   /* an entry is being typed */
    bool error;
    char text[32];
};

/* each button sends one character to press() */
static const char keys[GRID_ROWS][GRID_COLS] = {
    {'c', '<', '%', '/'},
    {'7', '8', '9', '*'},
    {'4', '5', '6', '-'},
    {'1', '2', '3', '+'},
    {'n', '0', 0, '='},
};

static void format(struct calculator *c)
{
    if (c->error)
        kstrlcpy(c->text, "Error", sizeof(c->text));
    else
        ksnprintf(c->text, sizeof(c->text), "%lld",
                  c->typing || !c->op ? c->entry : c->total);
}

static bool combine(long long a, long long b, char op, long long *out)
{
    switch (op) {
    case '+': return !__builtin_add_overflow(a, b, out);
    case '-': return !__builtin_sub_overflow(a, b, out);
    case '*': return !__builtin_mul_overflow(a, b, out);
    case '/':
    case '%':
        if (!b || (b == -1 && a == INT64_MIN))
            return false;
        *out = op == '/' ? a / b : a % b;
        return true;
    default:
        *out = b;
        return true;
    }
}

static void press(struct calculator *c, char k)
{
    if (c->error && k != 'c')
        return;
    if (k >= '0' && k <= '9') {
        long long next;
        long long digit = k - '0';
        if (!c->typing)
            c->entry = 0;
        if (!__builtin_mul_overflow(c->entry, 10, &next) &&
            !__builtin_add_overflow(next, c->entry < 0 ? -digit : digit,
                                    &next))
            c->entry = next;
        c->typing = true;
    } else if (k == 'c') {
        memset(c, 0, sizeof(*c));
    } else if (k == '<') {
        if (c->typing)
            c->entry /= 10;
    } else if (k == 'n') {
        if (!c->typing && c->op)
            c->entry = c->total;
        if (c->entry == INT64_MIN)
            c->error = true;
        else
            c->entry = -c->entry;
        c->typing = true;
    } else { /* + - * / % = */
        if (c->typing || !c->op) {
            long long result;
            if (combine(c->total, c->entry, c->op, &result))
                c->total = result;
            else
                c->error = true;
        }
        c->typing = false;
        if (k == '=') {
            c->entry = c->total;
            c->op = 0;
        } else {
            c->op = k;
        }
    }
    format(c);
}

static struct rect key_rect(int w, int h, int row, int col)
{
    int bw = (w - 8) / GRID_COLS, bh = (h - 56) / GRID_ROWS;
    return (struct rect){4 + col * bw + 2, 52 + row * bh + 2, bw - 4, bh - 4};
}

static void calculator_click(struct window *w, int x, int y)
{
    struct rect c = wm_content(w);
    for (int row = 0; row < GRID_ROWS; row++)
        for (int col = 0; col < GRID_COLS; col++)
            if (keys[row][col] &&
                rect_contains(key_rect(c.w, c.h, row, col), x, y))
                press(w->state, keys[row][col]);
}

static void calculator_key(struct window *w, const struct input_event *e)
{
    char k = e->ch;
    if (k == '\n')
        k = '=';
    else if (k == '\b')
        k = '<';
    else if (k == 'C' || k == 27)
        k = 'c';
    for (const char *allowed = "0123456789+-*/%=<cn"; *allowed; allowed++)
        if (k == *allowed) {
            press(w->state, k);
            return;
        }
}

static void calculator_paint(struct window *w, struct surface *s, struct rect c)
{
    struct calculator *calc = w->state;
    const struct theme *t = theme();
    const char *text = calc->text[0] ? calc->text : "0";

    struct rect display = {c.x + 6, c.y + 6, c.w - 12, 42};
    gfx_fill(s, display, t->field);
    gfx_frame(s, display, t->border);
    int scale = (int)strlen(text) * CHAR_W * 2 <= display.w - 12 ? 2 : 1;
    gfx_text_scaled(s,
                    display.x + display.w - 6 -
                        (int)strlen(text) * CHAR_W * scale,
                    display.y + (display.h - CHAR_H * scale) / 2, text,
                    t->text, scale);

    for (int row = 0; row < GRID_ROWS; row++)
        for (int col = 0; col < GRID_COLS; col++) {
            char k = keys[row][col];
            if (!k)
                continue;
            struct rect r = key_rect(c.w, c.h, row, col);
            r.x += c.x;
            r.y += c.y;
            char label[4] = {k, 0, 0, 0};
            if (k == 'c')
                label[0] = 'C';
            if (k == 'n')
                kstrlcpy(label, "+/-", sizeof(label));
            gfx_round(s, r, 4, k == '=' ? t->accent : t->panel_hi);
            gfx_text_center(s, r, label, k == '=' ? t->accent_text : t->text);
        }
}

const char *calculator_display(const struct window *w)
{
    const struct calculator *c = w->state;
    return c->text[0] ? c->text : "0";
}

const struct app_info app_calculator = {
    .name = "Calculator",
    .w = 240, .h = 320, .min_w = 200, .min_h = 260,
    .state_size = sizeof(struct calculator),
    .ops = {.paint = calculator_paint, .key = calculator_key,
            .click = calculator_click},
};
