/*
 * System interface used by the desktop and applications.
 *
 * Apps use only this header, gfx.h, wm.h and klib.h: no port I/O and no
 * hardware access. The kernel implements it in kernel/sysapi.c; the host tests
 * implement it in tests/host/mock_sys.c.
 *
 * These are ordinary function calls. There is no user mode yet, so this is a
 * source-level boundary, not a security boundary.
 */
#pragma once
#include "klib.h"

struct sys_time {
    int year, month, day, hour, minute, second;
};

struct sys_meminfo {
    uint64_t phys_total_kb, phys_free_kb;
    uint64_t heap_total_kb, heap_used_kb;
};

struct sys_input_stats {
    uint64_t key_events, mouse_events, dropped_events;
};

uint64_t sys_uptime_ms(void);
void sys_time(struct sys_time *out);
void sys_meminfo(struct sys_meminfo *out);
void sys_input_stats(struct sys_input_stats *out);
const char *sys_cpu_name(void);
void *sys_alloc(size_t size); /* zeroed; NULL when out of memory */
void sys_free(void *p);
void sys_reboot(void);
void sys_shutdown(void);
