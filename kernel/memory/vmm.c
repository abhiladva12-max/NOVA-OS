/*
 * Final kernel address space (4-level paging):
 *   direct map  0xFFFF800000000000 -> 0..4 GiB, writable, never executable
 *   kernel      0xFFFFFFFF80100000: text R-X, rodata R--, data/bss RW-
 *   low half    unmapped, so NULL dereferences fault
 */
#include "arch.h"
#include "mem.h"

#define PTE_P 0x001ULL
#define PTE_W 0x002ULL
#define PTE_HUGE 0x080ULL
#define PTE_NX (1ULL << 63)
#define PTE_ADDR 0x000FFFFFFFFFF000ULL

extern char __text_start[], __rodata_start[], __data_start[], __kernel_end[];

static uint64_t pml4_phys;

static uint64_t new_table(void)
{
    uint64_t p = pmm_alloc_pages(1);
    if (!p)
        panic("vmm: out of memory for page tables");
    memset(P2V(p), 0, PAGE_SIZE);
    return p;
}

/* Return the table referenced by entry `index`, creating it if needed. */
static uint64_t child(uint64_t table_phys, unsigned index)
{
    uint64_t *table = P2V(table_phys);
    if (!(table[index] & PTE_P))
        table[index] = new_table() | PTE_P | PTE_W;
    return table[index] & PTE_ADDR;
}

static void map_4k(uint64_t virt, uint64_t phys, uint64_t flags)
{
    uint64_t t = child(pml4_phys, (virt >> 39) & 511);
    t = child(t, (virt >> 30) & 511);
    t = child(t, (virt >> 21) & 511);
    ((uint64_t *)P2V(t))[(virt >> 12) & 511] = phys | flags;
}

void vmm_init(bool nx)
{
    uint64_t no_exec = nx ? PTE_NX : 0;
    pml4_phys = new_table();

    uint64_t pdpt = child(pml4_phys, (DIRECT_MAP >> 39) & 511);
    for (unsigned g = 0; g < 4; g++) {
        uint64_t *pd = P2V(child(pdpt, g));
        for (uint64_t i = 0; i < 512; i++)
            pd[i] = ((g * 512ULL + i) << 21) | PTE_P | PTE_W | PTE_HUGE |
                    no_exec;
    }

    for (uint64_t v = (uint64_t)__text_start; v < (uint64_t)__kernel_end;
         v += PAGE_SIZE) {
        uint64_t flags = PTE_P;
        if (v >= (uint64_t)__data_start)
            flags |= PTE_W | no_exec;
        else if (v >= (uint64_t)__rodata_start)
            flags |= no_exec;
        map_4k(v, v - KERNEL_VMA, flags);
    }

    __asm__ volatile("mov %0, %%cr3" : : "r"(pml4_phys) : "memory");
}

bool vmm_query(uint64_t virt, uint64_t *phys, bool *writable, bool *executable)
{
    uint64_t table = pml4_phys;
    bool w = true, x = true;

    for (int shift = 39; shift >= 12; shift -= 9) {
        uint64_t e = ((uint64_t *)P2V(table))[(virt >> shift) & 511];
        if (!(e & PTE_P))
            return false;
        w = w && (e & PTE_W);
        x = x && !(e & PTE_NX);
        if (shift == 12 || (shift == 21 && (e & PTE_HUGE))) {
            uint64_t mask = (1ULL << shift) - 1;
            if (phys)
                *phys = (e & PTE_ADDR & ~mask) | (virt & mask);
            if (writable)
                *writable = w;
            if (executable)
                *executable = x;
            return true;
        }
        table = e & PTE_ADDR;
    }
    return false;
}
