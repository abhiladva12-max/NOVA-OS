#include "gfx.h"
#include "font_data.h"

bool rect_intersect(struct rect a, struct rect b, struct rect *out)
{
    int x0 = a.x > b.x ? a.x : b.x;
    int y0 = a.y > b.y ? a.y : b.y;
    int x1 = a.x + a.w < b.x + b.w ? a.x + a.w : b.x + b.w;
    int y1 = a.y + a.h < b.y + b.h ? a.y + a.h : b.y + b.h;
    if (x1 <= x0 || y1 <= y0) {
        if (out)
            *out = (struct rect){0, 0, 0, 0};
        return false;
    }
    if (out)
        *out = (struct rect){x0, y0, x1 - x0, y1 - y0};
    return true;
}

struct rect rect_union(struct rect a, struct rect b)
{
    int x0 = a.x < b.x ? a.x : b.x;
    int y0 = a.y < b.y ? a.y : b.y;
    int x1 = a.x + a.w > b.x + b.w ? a.x + a.w : b.x + b.w;
    int y1 = a.y + a.h > b.y + b.h ? a.y + a.h : b.y + b.h;
    return (struct rect){x0, y0, x1 - x0, y1 - y0};
}

void gfx_surface(struct surface *s, uint32_t *px, int w, int h, int stride)
{
    s->px = px;
    s->w = w;
    s->h = h;
    s->stride = stride;
    s->clip = (struct rect){0, 0, w, h};
}

void gfx_clip(struct surface *s, struct rect r)
{
    rect_intersect(r, (struct rect){0, 0, s->w, s->h}, &s->clip);
}

/* alpha 0..255 */
static uint32_t mix(uint32_t dst, uint32_t src, int alpha)
{
    uint32_t a = (uint32_t)(alpha + (alpha >> 7)); /* 0..256 */
    uint32_t rb = ((src & 0xFF00FF) * a + (dst & 0xFF00FF) * (256 - a)) >> 8;
    uint32_t g = ((src & 0x00FF00) * a + (dst & 0x00FF00) * (256 - a)) >> 8;
    return (rb & 0xFF00FF) | (g & 0x00FF00);
}

static void plot(struct surface *s, int x, int y, uint32_t color, int alpha)
{
    if (!rect_contains(s->clip, x, y))
        return;
    uint32_t *p = &s->px[y * s->stride + x];
    *p = alpha >= 255 ? color : mix(*p, color, alpha);
}

void gfx_fill(struct surface *s, struct rect r, uint32_t color)
{
    if (!rect_intersect(r, s->clip, &r))
        return;
    for (int y = r.y; y < r.y + r.h; y++) {
        uint32_t *p = &s->px[y * s->stride + r.x];
        for (int x = 0; x < r.w; x++)
            p[x] = color;
    }
}

void gfx_blend(struct surface *s, struct rect r, uint32_t color, int alpha)
{
    if (!rect_intersect(r, s->clip, &r))
        return;
    for (int y = r.y; y < r.y + r.h; y++) {
        uint32_t *p = &s->px[y * s->stride + r.x];
        for (int x = 0; x < r.w; x++)
            p[x] = mix(p[x], color, alpha);
    }
}

void gfx_frame(struct surface *s, struct rect r, uint32_t color)
{
    gfx_fill(s, (struct rect){r.x, r.y, r.w, 1}, color);
    gfx_fill(s, (struct rect){r.x, r.y + r.h - 1, r.w, 1}, color);
    gfx_fill(s, (struct rect){r.x, r.y, 1, r.h}, color);
    gfx_fill(s, (struct rect){r.x + r.w - 1, r.y, 1, r.h}, color);
}

/* Coverage (0..255) of pixel (dx,dy) from a circle centre, using 4x4 samples. */
static int coverage(int dx2, int dy2, int radius)
{
    /* dx2, dy2: pixel's left/top offset from the centre, in whole pixels */
    int inside = 0, limit = 64 * radius * radius;
    for (int j = 0; j < 4; j++)
        for (int i = 0; i < 4; i++) {
            int x = dx2 * 8 + i * 2 + 1, y = dy2 * 8 + j * 2 + 1;
            if (x * x + y * y <= limit)
                inside++;
        }
    return inside * 255 / 16;
}

void gfx_round(struct surface *s, struct rect r, int radius, uint32_t color)
{
    if (radius * 2 > r.w)
        radius = r.w / 2;
    if (radius * 2 > r.h)
        radius = r.h / 2;
    gfx_fill(s, (struct rect){r.x, r.y + radius, r.w, r.h - 2 * radius}, color);
    gfx_fill(s, (struct rect){r.x + radius, r.y, r.w - 2 * radius, radius},
             color);
    gfx_fill(s, (struct rect){r.x + radius, r.y + r.h - radius,
                              r.w - 2 * radius, radius}, color);
    for (int j = 0; j < radius; j++)
        for (int i = 0; i < radius; i++) {
            int a = coverage(radius - 1 - i, radius - 1 - j, radius);
            if (!a)
                continue;
            plot(s, r.x + i, r.y + j, color, a);
            plot(s, r.x + r.w - 1 - i, r.y + j, color, a);
            plot(s, r.x + i, r.y + r.h - 1 - j, color, a);
            plot(s, r.x + r.w - 1 - i, r.y + r.h - 1 - j, color, a);
        }
}

void gfx_vgradient(struct surface *s, struct rect r, uint32_t top, uint32_t bot)
{
    for (int y = 0; y < r.h; y++) {
        int a = r.h > 1 ? y * 255 / (r.h - 1) : 0;
        gfx_fill(s, (struct rect){r.x, r.y + y, r.w, 1}, mix(top, bot, a));
    }
}

void gfx_disc(struct surface *s, int cx, int cy, int radius, uint32_t color,
              int alpha)
{
    struct rect box = {cx - radius, cy - radius, 2 * radius + 1,
                       2 * radius + 1};
    if (!rect_intersect(box, s->clip, &box))
        return;
    int r2 = radius * radius + radius;
    for (int y = box.y; y < box.y + box.h; y++)
        for (int x = box.x; x < box.x + box.w; x++)
            if ((x - cx) * (x - cx) + (y - cy) * (y - cy) <= r2)
                plot(s, x, y, color, alpha);
}

void gfx_line(struct surface *s, int x0, int y0, int x1, int y1, uint32_t c)
{
    int dx = x1 > x0 ? x1 - x0 : x0 - x1;
    int dy = y1 > y0 ? y0 - y1 : y1 - y0;
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        plot(s, x0, y0, c, 255);
        if (x0 == x1 && y0 == y1)
            break;
        int e2 = 2 * err;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

/* Copy the same rectangle from src to dst (both screen sized). */
void gfx_blit(struct surface *dst, const struct surface *src, struct rect r)
{
    if (!rect_intersect(r, dst->clip, &r) ||
        !rect_intersect(r, (struct rect){0, 0, src->w, src->h}, &r))
        return;
    for (int y = r.y; y < r.y + r.h; y++)
        memcpy(&dst->px[y * dst->stride + r.x],
               &src->px[y * src->stride + r.x], (size_t)r.w * 4);
}

void gfx_mask(struct surface *s, int x, int y, const char *const *rows, int n,
              uint32_t edge, uint32_t body)
{
    for (int j = 0; j < n; j++)
        for (int i = 0; rows[j][i]; i++) {
            if (rows[j][i] == 'X')
                plot(s, x + i, y + j, edge, 255);
            else if (rows[j][i] == 'o')
                plot(s, x + i, y + j, body, 255);
        }
}

static void draw_char(struct surface *s, int x, int y, char c, uint32_t color,
                      int scale)
{
    unsigned code = (unsigned char)c;
    if (code < 32 || code > 126)
        code = '?';
    if (!rect_intersect((struct rect){x, y, CHAR_W * scale, CHAR_H * scale},
                        s->clip, NULL))
        return;
    const unsigned char *glyph = font_alpha[code - 32];
    for (int j = 0; j < CHAR_H * scale; j++)
        for (int i = 0; i < CHAR_W * scale; i++) {
            int a = glyph[(j / scale) * CHAR_W + i / scale];
            if (a)
                plot(s, x + i, y + j, color, a);
        }
}

void gfx_text_scaled(struct surface *s, int x, int y, const char *text,
                     uint32_t color, int scale)
{
    for (; *text; text++, x += CHAR_W * scale)
        draw_char(s, x, y, *text, color, scale);
}

void gfx_text(struct surface *s, int x, int y, const char *text, uint32_t color)
{
    gfx_text_scaled(s, x, y, text, color, 1);
}

void gfx_text_n(struct surface *s, int x, int y, const char *text,
                int max_chars, uint32_t color)
{
    for (int i = 0; i < max_chars && text[i]; i++)
        draw_char(s, x + i * CHAR_W, y, text[i], color, 1);
}

void gfx_text_center(struct surface *s, struct rect r, const char *text,
                     uint32_t color)
{
    int w = (int)strlen(text) * CHAR_W;
    gfx_text(s, r.x + (r.w - w) / 2, r.y + (r.h - CHAR_H) / 2, text, color);
}
