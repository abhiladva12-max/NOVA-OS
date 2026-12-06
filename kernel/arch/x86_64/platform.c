/* CPU identification, real-time clock and power control. */
#include "arch.h"

static struct cpu_info info;

static void cpuid(uint32_t leaf, uint32_t r[4])
{
    __asm__ volatile("cpuid" : "=a"(r[0]), "=b"(r[1]), "=c"(r[2]), "=d"(r[3])
                             : "a"(leaf), "c"(0));
}

void cpu_detect(void)
{
    uint32_t r[4];

    cpuid(0, r);
    memcpy(info.vendor + 0, &r[1], 4);
    memcpy(info.vendor + 4, &r[3], 4);
    memcpy(info.vendor + 8, &r[2], 4);

    cpuid(0x80000000, r);
    uint32_t max_ext = r[0];
    if (max_ext >= 0x80000001) {
        cpuid(0x80000001, r);
        info.nx = r[3] & (1u << 20);
    }
    if (max_ext >= 0x80000004) {
        for (uint32_t i = 0; i < 3; i++) {
            cpuid(0x80000002 + i, r);
            memcpy(info.brand + i * 16, r, 16);
        }
    } else {
        kstrlcpy(info.brand, info.vendor, sizeof(info.brand));
    }
}

const struct cpu_info *cpu_info(void)
{
    return &info;
}

static uint8_t cmos(uint8_t reg)
{
    outb(0x70, reg);
    io_wait();
    return inb(0x71);
}

static void rtc_raw(uint8_t v[6])
{
    static const uint8_t regs[6] = {0x00, 0x02, 0x04, 0x07, 0x08, 0x09};
    for (int i = 0; i < 100000 && (cmos(0x0A) & 0x80); i++)
        ;
    for (int i = 0; i < 6; i++)
        v[i] = cmos(regs[i]);
}

void rtc_read(struct sys_time *out)
{
    uint8_t a[6], b[6];

    rtc_raw(a);
    for (int tries = 0; tries < 4; tries++) { /* until two reads agree */
        rtc_raw(b);
        if (!memcmp(a, b, 6))
            break;
        memcpy(a, b, 6);
    }

    uint8_t status = cmos(0x0B);
    bool pm = a[2] & 0x80;
    a[2] &= 0x7F;
    if (!(status & 0x04)) /* BCD */
        for (int i = 0; i < 6; i++)
            a[i] = (a[i] & 0x0F) + (a[i] >> 4) * 10;
    if (!(status & 0x02)) /* 12-hour clock */
        a[2] = (a[2] % 12) + (pm ? 12 : 0);

    out->second = a[0];
    out->minute = a[1];
    out->hour = a[2];
    out->day = a[3];
    out->month = a[4];
    out->year = 2000 + a[5];
}

void power_reboot(void)
{
    cli();
    for (int i = 0; i < 100000 && (inb(0x64) & 0x02); i++)
        ;
    outb(0x64, 0xFE); /* pulse the CPU reset line */
    for (int i = 0; i < 100000; i++)
        io_wait();

    /* fallback: an empty IDT turns the next exception into a triple fault */
    struct __attribute__((packed)) {
        uint16_t limit;
        uint64_t base;
    } null_idt = {0, 0};
    __asm__ volatile("lidt %0; int3" : : "m"(null_idt));
    for (;;)
        __asm__ volatile("hlt");
}

/* Emulator power-off ports only. Real hardware needs ACPI (not implemented). */
void power_off(void)
{
    outw(0x604, 0x2000);  /* QEMU */
    outw(0xB004, 0x2000); /* Bochs, old QEMU */
    outw(0x4004, 0x3400); /* VirtualBox */
}
