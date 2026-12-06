/* IDT, CPU exception reporting and IRQ dispatch. */
#include "arch.h"

struct __attribute__((packed)) idt_gate {
    uint16_t offset_low;
    uint16_t selector;
    uint8_t ist;
    uint8_t type;
    uint16_t offset_mid;
    uint32_t offset_high;
    uint32_t zero;
};

struct __attribute__((packed)) table_ptr {
    uint16_t limit;
    uint64_t base;
};

extern const uint64_t isr_stub_table[48];

static struct idt_gate idt[256];
static irq_handler_t handlers[16];
static volatile uint64_t breakpoints;

static const char *const exception_names[32] = {
    "Divide error", "Debug", "NMI", "Breakpoint", "Overflow", "Bound range",
    "Invalid opcode", "Device not available", "Double fault",
    "Coprocessor overrun", "Invalid TSS", "Segment not present",
    "Stack fault", "General protection", "Page fault", "Reserved",
    "x87 error", "Alignment check", "Machine check", "SIMD error",
    "Virtualization", "Control protection", "Reserved", "Reserved",
    "Reserved", "Reserved", "Reserved", "Reserved", "Hypervisor injection",
    "VMM communication", "Security", "Reserved",
};

void idt_init(void)
{
    for (int v = 0; v < 48; v++) {
        uint64_t addr = isr_stub_table[v];
        idt[v].offset_low = addr & 0xFFFF;
        idt[v].selector = 0x08;
        idt[v].ist = (v == 8) ? 1 : 0;
        idt[v].type = 0x8E; /* present, ring 0, interrupt gate */
        idt[v].offset_mid = (addr >> 16) & 0xFFFF;
        idt[v].offset_high = addr >> 32;
    }
    struct table_ptr ptr = {sizeof(idt) - 1, (uint64_t)idt};
    __asm__ volatile("lidt %0" : : "m"(ptr));
}

void irq_register(int irq, irq_handler_t handler)
{
    handlers[irq] = handler;
    pic_unmask(irq);
}

uint64_t breakpoint_count(void)
{
    return breakpoints;
}

void isr_dispatch(struct isr_frame *f)
{
    if (f->vector == 3) { /* used by the boot self-test */
        breakpoints++;
        return;
    }
    if (f->vector < 32) {
        uint64_t cr2;
        __asm__ volatile("mov %%cr2, %0" : "=r"(cr2));
        panic("CPU exception %lu (%s) error=%lx rip=%p cr2=%p rsp=%p",
              f->vector, exception_names[f->vector], f->error,
              (void *)f->rip, (void *)cr2, (void *)f->rsp);
    }

    int irq = (int)f->vector - 32;
    if (pic_is_spurious(irq))
        return;
    if (handlers[irq])
        handlers[irq]();
    pic_eoi(irq);
}
