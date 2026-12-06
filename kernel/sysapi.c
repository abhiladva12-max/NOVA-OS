/* Kernel side of include/sys.h. */
#include "arch.h"
#include "input.h"
#include "mem.h"

uint64_t sys_uptime_ms(void) { return pit_uptime_ms(); }

void sys_time(struct sys_time *out) { rtc_read(out); }

void sys_meminfo(struct sys_meminfo *out)
{
    struct heap_stats h;
    heap_get_stats(&h);
    out->phys_total_kb = pmm_total_count() * 4;
    out->phys_free_kb = pmm_free_count() * 4;
    out->heap_total_kb = h.total / 1024;
    out->heap_used_kb = h.used / 1024;
}

void sys_input_stats(struct sys_input_stats *out)
{
    ps2_stats(&out->key_events, &out->mouse_events);
    out->dropped_events = evq_dropped();
}

const char *sys_cpu_name(void) { return cpu_info()->brand; }

void *sys_alloc(size_t size) { return kzalloc(size); }

void sys_free(void *p)
{
    if (!kfree(p))
        klog("[heap] invalid free of %p", p);
}

void sys_reboot(void)
{
    klog("[power] restarting");
    power_reboot();
}

void sys_shutdown(void)
{
    klog("[power] shutting down");
    power_off();
    for (int i = 0; i < 100000; i++) /* give the emulator a moment */
        io_wait();
    halt_with_message("Power off is not supported here. Close the machine.");
}
