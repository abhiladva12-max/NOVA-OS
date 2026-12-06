#include "klib.h"

struct out {
    char *buf;
    size_t cap, len;
};

static void put(struct out *o, char c)
{
    if (o->len + 1 < o->cap)
        o->buf[o->len] = c;
    o->len++;
}

static void put_field(struct out *o, const char *s, size_t len, int width,
                      bool left, char pad)
{
    int fill = width > (int)len ? width - (int)len : 0;
    if (!left)
        while (fill-- > 0)
            put(o, pad);
    for (size_t i = 0; i < len; i++)
        put(o, s[i]);
    if (left)
        while (fill-- > 0)
            put(o, ' ');
}

int kvsnprintf(char *buf, size_t n, const char *fmt, va_list ap)
{
    struct out o = {buf, n, 0};

    for (; *fmt; fmt++) {
        if (*fmt != '%') {
            put(&o, *fmt);
            continue;
        }
        fmt++;
        bool left = false;
        char pad = ' ';
        int width = 0, longness = 0;
        for (; *fmt == '-' || *fmt == '0'; fmt++) {
            if (*fmt == '-')
                left = true;
            else
                pad = '0';
        }
        for (; *fmt >= '0' && *fmt <= '9'; fmt++)
            width = width * 10 + (*fmt - '0');
        for (; *fmt == 'l' || *fmt == 'z'; fmt++)
            longness++;

        char tmp[32];
        int pos = sizeof(tmp);
        unsigned long long value = 0;
        unsigned base = 10;
        bool negative = false;
        const char *digits = "0123456789abcdef";

        switch (*fmt) {
        case 's': {
            const char *s = va_arg(ap, const char *);
            if (!s)
                s = "(null)";
            put_field(&o, s, strlen(s), width, left, ' ');
            continue;
        }
        case 'c':
            tmp[0] = (char)va_arg(ap, int);
            put_field(&o, tmp, 1, width, left, ' ');
            continue;
        case 'd':
        case 'i': {
            long long v = longness ? va_arg(ap, long) : va_arg(ap, int);
            negative = v < 0;
            value = negative ? 0ULL - (unsigned long long)v
                             : (unsigned long long)v;
            break;
        }
        case 'X':
            digits = "0123456789ABCDEF";
            /* fall through */
        case 'x':
            base = 16;
            /* fall through */
        case 'u':
            value = longness ? va_arg(ap, unsigned long)
                             : va_arg(ap, unsigned int);
            break;
        case 'p':
            base = 16;
            value = (uintptr_t)va_arg(ap, void *);
            put(&o, '0');
            put(&o, 'x');
            break;
        case '\0':
            fmt--;
            continue;
        default:
            put(&o, *fmt);
            continue;
        }

        do {
            tmp[--pos] = digits[value % base];
            value /= base;
        } while (value);
        if (negative) {
            if (pad == '0') {
                put(&o, '-');
                width--;
            } else {
                tmp[--pos] = '-';
            }
        }
        put_field(&o, tmp + pos, sizeof(tmp) - pos, width, left, pad);
    }

    if (n)
        buf[o.len < n ? o.len : n - 1] = '\0';
    return (int)o.len;
}

int ksnprintf(char *buf, size_t n, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = kvsnprintf(buf, n, fmt, ap);
    va_end(ap);
    return r;
}
