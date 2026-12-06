/* Software drawing into 32-bit XRGB surfaces. No hardware access. */
#pragma once
#include "klib.h"

#define CHAR_W 8
#define CHAR_H 16

struct rect {
    int x, y, w, h;
};

struct surface {
    uint32_t *px;
    int w, h, stride; /* stride in pixels */
    struct rect clip; /* always inside the surface */
};

static inline bool rect_contains(struct rect r, int x, int y)
{
    return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h;
}

static inline struct rect rect_grow(struct rect r, int n)
{
    return (struct rect){r.x - n, r.y - n, r.w + 2 * n, r.h + 2 * n};
}

bool rect_intersect(struct rect a, struct rect b, struct rect *out);
struct rect rect_union(struct rect a, struct rect b);

void gfx_surface(struct surface *s, uint32_t *px, int w, int h, int stride);
void gfx_clip(struct surface *s, struct rect r); /* r limited to the surface */

void gfx_fill(struct surface *s, struct rect r, uint32_t color);
void gfx_blend(struct surface *s, struct rect r, uint32_t color, int alpha);
void gfx_frame(struct surface *s, struct rect r, uint32_t color);
void gfx_round(struct surface *s, struct rect r, int radius, uint32_t color);
void gfx_vgradient(struct surface *s, struct rect r, uint32_t top, uint32_t bot);
void gfx_disc(struct surface *s, int cx, int cy, int radius, uint32_t color,
              int alpha);
void gfx_line(struct surface *s, int x0, int y0, int x1, int y1, uint32_t c);
void gfx_blit(struct surface *dst, const struct surface *src, struct rect r);
void gfx_mask(struct surface *s, int x, int y, const char *const *rows, int n,
              uint32_t edge, uint32_t body); /* 'X' = edge, 'o' = body */

void gfx_text(struct surface *s, int x, int y, const char *text, uint32_t color);
void gfx_text_scaled(struct surface *s, int x, int y, const char *text,
                     uint32_t color, int scale);
/* Draw at most max_chars characters. */
void gfx_text_n(struct surface *s, int x, int y, const char *text,
                int max_chars, uint32_t color);
void gfx_text_center(struct surface *s, struct rect r, const char *text,
                     uint32_t color);
