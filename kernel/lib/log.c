/* Log ring buffer. Call from normal kernel context, not from IRQ handlers. */
#include "klib.h"

static char lines[LOG_LINES][LOG_LINE_LEN];
static int next_line, kept;
static void (*log_sink)(const char *);

void log_set_sink(void (*sink)(const char *))
{
    log_sink = sink;
}

void klog(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    kvsnprintf(lines[next_line], LOG_LINE_LEN, fmt, ap);
    va_end(ap);
    if (log_sink)
        log_sink(lines[next_line]);
    next_line = (next_line + 1) % LOG_LINES;
    if (kept < LOG_LINES)
        kept++;
}

int log_count(void)
{
    return kept;
}

const char *log_line(int index)
{
    if (index < 0 || index >= kept)
        return "";
    return lines[(next_line - kept + index + LOG_LINES) % LOG_LINES];
}
