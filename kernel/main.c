/* Kernel initialisation and the main event loop. */
#include "arch.h"
#include "bootinfo.h"
#include "desktop.h"
#include "input.h"
#include "mem.h"

extern char __kernel_end[];

static struct boot_info boot;
static uint8_t *framebuffer;
static uint32_t *backbuffer;

/* Copy one finished rectangle from the back buffer to the screen. */
static void present(struct rect r)
{
    unsigned bytes = boot.fb_bpp / 8;
    for (int y = r.y; y < r.y + r.h; y++) {
        const uint32_t *src = backbuffer + (size_t)y * boot.fb_width + r.x;
        uint8_t *dst = framebuffer + (size_t)y * boot.fb_pitch + r.x * bytes;
        if (bytes == 4 && boot.fb_red_pos == 16) {
            memcpy(dst, src, (size_t)r.w * 4);
            continue;
        }
        for (int x = 0; x < r.w; x++, dst += bytes) {
            uint32_t c = src[x];
            if (boot.fb_red_pos == 0) /* BGR display */
                c = (c & 0x00FF00) | (c >> 16) | ((c & 0xFF) << 16);
            dst[0] = c & 0xFF;
            dst[1] = (c >> 8) & 0xFF;
            dst[2] = (c >> 16) & 0xFF;
        }
    }
}

static void memory_init(uint32_t info_phys)
{
    pmm_init();
    for (int i = 0; i < boot.region_count; i++)
        if (boot.regions[i].type == 1)
            pmm_add_region(boot.regions[i].base, boot.regions[i].length);
    for (int i = 0; i < boot.region_count; i++)
        if (boot.regions[i].type != 1)
            pmm_reserve(boot.regions[i].base, boot.regions[i].length);

    pmm_reserve(0, 0x100000); /* firmware, VGA */
    pmm_reserve(0x100000, (uint64_t)__kernel_end - KERNEL_VMA - 0x100000);
    pmm_reserve(info_phys, boot.info_size);
    klog("[mem] %lu MiB usable, %lu MiB free", pmm_total_count() / 256,
         pmm_free_count() / 256);
}

static void check(const char *name, bool ok)
{
    klog("[selftest] %s: %s", name, ok ? "PASS" : "FAIL");
    if (!ok)
        panic("self-test failed: %s", name);
}

static void selftest_exceptions(void)
{
    uint64_t before = breakpoint_count();
    __asm__ volatile("int3");
    check("exception", breakpoint_count() == before + 1);
}

static void selftest_memory(bool nx)
{
    uint64_t free_before = pmm_free_count();
    uint64_t a = pmm_alloc_pages(1), b = pmm_alloc_pages(3);
    bool ok = a && b && a != b;
    if (ok) {
        volatile uint64_t *pa = P2V(a), *pb = P2V(b);
        *pa = 0x1111;
        *pb = 0x2222;
        ok = *pa == 0x1111 && *pb == 0x2222;
    }
    ok = ok && pmm_free_pages(a, 1) && pmm_free_pages(b, 3) &&
         !pmm_free_pages(a, 1) && pmm_free_count() == free_before;
    check("pmm", ok);

    struct heap_stats s0, s1;
    heap_get_stats(&s0);
    uint8_t *p = kmalloc(100), *q = kmalloc(5000);
    ok = p && q;
    if (ok) {
        memset(p, 0xAA, 100);
        memset(q, 0x55, 5000);
        ok = p[99] == 0xAA && q[0] == 0x55;
    }
    ok = ok && kfree(p) && kfree(q) && !kfree(p) && heap_check();
    heap_get_stats(&s1);
    check("heap", ok && s0.used == s1.used);

    uint64_t phys;
    bool w, x;
    ok = vmm_query((uint64_t)&selftest_memory, &phys, &w, &x) && !w && x;
    static const char constant[] = "ro";
    ok = ok && vmm_query((uint64_t)constant, &phys, &w, &x) && !w && (!nx || !x);
    ok = ok && vmm_query((uint64_t)&boot, &phys, &w, &x) && w && (!nx || !x);
    ok = ok && !vmm_query(0, &phys, &w, &x); /* NULL is unmapped */
    check("paging", ok);
}

static void selftest_timer(void)
{
    uint64_t start = pit_uptime_ms();
    for (uint64_t i = 0; i < 500000000ULL && pit_uptime_ms() == start; i++)
        __asm__ volatile("pause");
    check("timer-irq", pit_uptime_ms() != start);
}

void kmain(uint32_t magic, uint32_t info_phys)
{
    serial_init();
    log_set_sink(serial_log_line);
    klog("[boot] " OS_NAME " " OS_VERSION);

    gdt_init();
    idt_init();
    if (magic != MB2_BOOT_MAGIC)
        panic("not started by a Multiboot2 loader (magic=%x)", magic);
    cpu_detect();
    klog("[cpu] %s (NX %s)", cpu_info()->brand,
         cpu_info()->nx ? "yes" : "no");

    if (!mb2_parse(P2V(info_phys), &boot))
        panic("boot information is missing or damaged");
    if (boot.fb_type != 1 || (boot.fb_bpp != 32 && boot.fb_bpp != 24))
        panic("no RGB framebuffer (type=%d bpp=%d)", boot.fb_type,
              boot.fb_bpp);
    if (boot.fb_width < 800 || boot.fb_height < 600 || boot.fb_width > 2560 ||
        boot.fb_height > 1600)
        panic("unsupported resolution %ux%u", boot.fb_width, boot.fb_height);
    if (boot.fb_addr + (uint64_t)boot.fb_pitch * boot.fb_height > (4ULL << 30))
        panic("framebuffer above 4 GiB is not supported");
    framebuffer = P2V(boot.fb_addr);
    panic_set_framebuffer(framebuffer, boot.fb_width, boot.fb_height,
                          boot.fb_pitch, boot.fb_bpp);
    klog("[boot] framebuffer %ux%ux%u", boot.fb_width, boot.fb_height,
         boot.fb_bpp);

    memory_init(info_phys);
    vmm_init(cpu_info()->nx);

    size_t pixels = (size_t)boot.fb_width * boot.fb_height;
    size_t heap_bytes = pixels * 4 * 2 + (8u << 20);
    uint64_t heap_phys = pmm_alloc_pages(heap_bytes / PAGE_SIZE);
    if (!heap_phys)
        panic("not enough memory for the kernel heap (%zu MiB)",
              heap_bytes >> 20);
    heap_init(P2V(heap_phys), heap_bytes / PAGE_SIZE * PAGE_SIZE);

    selftest_exceptions();
    selftest_memory(cpu_info()->nx);

    pic_init();
    pit_init(100);
    ps2_init();

    backbuffer = kmalloc(pixels * 4);
    uint32_t *wallpaper = kmalloc(pixels * 4);
    if (!backbuffer || !wallpaper)
        panic("not enough memory for the screen buffers");
    desktop_init(backbuffer, wallpaper, (int)boot.fb_width,
                 (int)boot.fb_height);

    ps2_flush(); /* a stale byte would block further keyboard IRQs */
    sti();
    selftest_timer();
    klog("[boot] desktop ready in %lu ms after timer start", pit_uptime_ms());
    desktop_notify("Welcome. The desktop is ready.");

    bool saw_key = false, saw_mouse = false;
    for (;;) {
        struct input_event e;
        while (evq_pop(&e)) {
            if (e.type == INPUT_KEY && !saw_key) {
                saw_key = true;
                klog("[input] first keyboard event");
            }
            if (e.type == INPUT_MOUSE && !saw_mouse) {
                saw_mouse = true;
                klog("[input] first mouse event");
            }
            desktop_tick(pit_uptime_ms());
            desktop_event(&e);
        }
        desktop_tick(pit_uptime_ms());
        desktop_compose(present);

        cli(); /* check and sleep without losing a wake-up */
        if (evq_empty())
            sti_hlt();
        else
            sti();
    }
}
