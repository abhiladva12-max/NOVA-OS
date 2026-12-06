/* PS/2 mouse packet decoder (3 bytes, or 4 with a scroll wheel). */
#include "input.h"

bool mouse_decode(struct mouse_state *s, uint8_t byte, struct input_event *out)
{
    /* bit 3 is always set in the first byte; use it to resynchronise */
    if (s->have == 0 && !(byte & 0x08))
        return false;
    s->packet[s->have++] = byte;
    if (s->have < (s->wheel ? 4 : 3))
        return false;
    s->have = 0;

    uint8_t flags = s->packet[0];
    memset(out, 0, sizeof(*out));
    out->type = INPUT_MOUSE;
    out->buttons = flags & 0x07;
    if (!(flags & 0xC0)) { /* drop motion if a counter overflowed */
        int dx = s->packet[1] - ((flags & 0x10) ? 256 : 0);
        int dy = s->packet[2] - ((flags & 0x20) ? 256 : 0);
        out->dx = (int16_t)dx;
        out->dy = (int16_t)-dy; /* the device reports +y as up */
    }
    if (s->wheel)
        out->wheel = (int8_t)s->packet[3];
    return true;
}
