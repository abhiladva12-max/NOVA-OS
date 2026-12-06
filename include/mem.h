/* Physical page allocator, kernel heap and virtual memory. */
#pragma once
#include "klib.h"

#define PAGE_SIZE 4096ULL
#define PMM_MAX_FRAMES (1u << 20) /* manages up to 4 GiB */

void pmm_init(void);                              /* everything reserved */
void pmm_add_region(uint64_t base, uint64_t len); /* usable RAM */
void pmm_reserve(uint64_t base, uint64_t len);
uint64_t pmm_alloc_pages(size_t count);           /* contiguous; 0 = failure */
bool pmm_free_pages(uint64_t phys, size_t count); /* false = invalid free */
uint64_t pmm_total_count(void);                   /* usable frames reported */
uint64_t pmm_free_count(void);

struct heap_stats {
    size_t total, used, largest_free, blocks;
};

void heap_init(void *base, size_t size);
void *kmalloc(size_t size); /* 16-byte aligned; NULL = out of memory */
void *kzalloc(size_t size);
bool kfree(void *p);        /* false = invalid or double free */
void heap_get_stats(struct heap_stats *out);
bool heap_check(void);      /* walks every block */

/* kernel only */
void vmm_init(bool nx);
bool vmm_query(uint64_t virt, uint64_t *phys, bool *writable, bool *executable);
