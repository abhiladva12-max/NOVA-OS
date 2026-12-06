/* GDT and TSS. The TSS gives double faults their own stack (IST1). */
#include "arch.h"

struct __attribute__((packed)) tss {
    uint32_t reserved0;
    uint64_t rsp[3];
    uint64_t reserved1;
    uint64_t ist[7];
    uint64_t reserved2;
    uint16_t reserved3;
    uint16_t iomap_base;
};

struct __attribute__((packed)) table_ptr {
    uint16_t limit;
    uint64_t base;
};

static struct tss tss;
static uint8_t df_stack[8192] __attribute__((aligned(16)));

/* null, kernel code, kernel data, user data, user code, TSS (2 slots).
 * The user segments are reserved for the future; nothing runs in ring 3 yet. */
static uint64_t gdt[7] = {
    0,
    0x00AF9A000000FFFFULL,
    0x00CF92000000FFFFULL,
    0x00CFF2000000FFFFULL,
    0x00AFFA000000FFFFULL,
    0,
    0,
};

extern void gdt_load(const struct table_ptr *ptr);

void gdt_init(void)
{
    uint64_t base = (uint64_t)&tss;
    uint64_t limit = sizeof(tss) - 1;

    tss.ist[0] = (uint64_t)(df_stack + sizeof(df_stack));
    tss.iomap_base = sizeof(tss);

    gdt[5] = (limit & 0xFFFF) | ((base & 0xFFFFFF) << 16) | (0x89ULL << 40) |
             (((limit >> 16) & 0xF) << 48) | (((base >> 24) & 0xFF) << 56);
    gdt[6] = base >> 32;

    struct table_ptr ptr = {sizeof(gdt) - 1, (uint64_t)gdt};
    gdt_load(&ptr);
    __asm__ volatile("ltr %0" : : "r"((uint16_t)0x28));
}
