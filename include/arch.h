/* x86-64 hardware layer. */
#pragma once
#include "klib.h"
#include "sys.h"

#define KERNEL_VMA 0xFFFFFFFF80000000ULL
#define DIRECT_MAP 0xFFFF800000000000ULL
#define P2V(p) ((void *)((uint64_t)(p) + DIRECT_MAP))

static inline void outb(uint16_t port, uint8_t v)
{
    __asm__ volatile("outb %0, %1" : : "a"(v), "Nd"(port));
}
static inline void outw(uint16_t port, uint16_t v)
{
    __asm__ volatile("outw %0, %1" : : "a"(v), "Nd"(port));
}
static inline uint8_t inb(uint16_t port)
{
    uint8_t v;
    __asm__ volatile("inb %1, %0" : "=a"(v) : "Nd"(port));
    return v;
}
static inline void io_wait(void) { outb(0x80, 0); }
static inline void cli(void) { __asm__ volatile("cli" : : : "memory"); }
static inline void sti(void) { __asm__ volatile("sti" : : : "memory"); }
/* "sti; hlt" cannot be split by an interrupt, so no wake-up is lost. */
static inline void sti_hlt(void) { __asm__ volatile("sti; hlt" : : : "memory"); }

struct isr_frame {
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8;
    uint64_t rbp, rdi, rsi, rdx, rcx, rbx, rax;
    uint64_t vector, error;
    uint64_t rip, cs, rflags, rsp, ss;
};

typedef void (*irq_handler_t)(void);

void serial_init(void);
void serial_log_line(const char *line);

void gdt_init(void);
void idt_init(void);
void irq_register(int irq, irq_handler_t handler); /* also unmasks the line */
uint64_t breakpoint_count(void);

void pic_init(void);
void pic_unmask(int irq);
void pic_eoi(int irq);
bool pic_is_spurious(int irq);

void pit_init(uint32_t hz);
uint64_t pit_uptime_ms(void);

void rtc_read(struct sys_time *out);

struct cpu_info {
    char vendor[13];
    char brand[49];
    bool nx;
};
void cpu_detect(void);
const struct cpu_info *cpu_info(void);

void ps2_init(void);
void ps2_flush(void);
void ps2_stats(uint64_t *keys, uint64_t *mice);

void power_reboot(void) __attribute__((noreturn));
void power_off(void);

void panic(const char *fmt, ...)
    __attribute__((noreturn, format(printf, 1, 2)));
void halt_with_message(const char *msg) __attribute__((noreturn));
void panic_set_framebuffer(void *fb, uint32_t width, uint32_t height,
                           uint32_t pitch, uint8_t bpp);
