#include "compositor.h"

static struct rect screen;
static struct rect rects[DAMAGE_MAX];
static int count;

void damage_init(int screen_w, int screen_h)
{
    screen = (struct rect){0, 0, screen_w, screen_h};
    count = 0;
}

void damage_add(struct rect r)
{
    if (!rect_intersect(r, screen, &r))
        return;

    /* merge with anything overlapping so no pixel is drawn twice */
    for (int i = 0; i < count; i++) {
        if (!rect_intersect(r, rects[i], NULL))
            continue;
        r = rect_union(r, rects[i]);
        rects[i] = rects[--count];
        i = -1; /* the bigger rectangle may now overlap others */
    }
    if (count == DAMAGE_MAX) {
        for (int i = 0; i < count; i++)
            r = rect_union(r, rects[i]);
        count = 0;
    }
    rects[count++] = r;
}

void damage_all(void)
{
    count = 1;
    rects[0] = screen;
}

int damage_take(struct rect *out)
{
    int n = count;
    for (int i = 0; i < n; i++)
        out[i] = rects[i];
    count = 0;
    return n;
}
