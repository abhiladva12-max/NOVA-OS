/* Host implementation of include/sys.h with predictable values. */
#include <stdlib.h>

#include "sys.h"

uint64_t mock_ms;
int mock_reboots, mock_shutdowns, mock_live_allocs;
bool mock_alloc_fails;

uint64_t sys_uptime_ms(void) { return mock_ms; }

void sys_time(struct sys_time *out)
{
    *out = (struct sys_time){2026, 1, 2, 13, 45, 30};
}

void sys_meminfo(struct sys_meminfo *out)
{
    *out = (struct sys_meminfo){523264, 498000, 14336, 6300};
}

void sys_input_stats(struct sys_input_stats *out)
{
    *out = (struct sys_input_stats){12, 34, 0};
}

const char *sys_cpu_name(void) { return "Host test CPU (not real hardware)"; }

void *sys_alloc(size_t size)
{
    if (mock_alloc_fails)
        return NULL;
    mock_live_allocs++;
    return calloc(1, size);
}

void sys_free(void *p)
{
    if (p)
        mock_live_allocs--;
    free(p);
}

void sys_reboot(void) { mock_reboots++; }
void sys_shutdown(void) { mock_shutdowns++; }
