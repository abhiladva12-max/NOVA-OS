/*
 * First-fit kernel heap with block splitting and coalescing.
 * Not interrupt-safe: never call it from an IRQ handler.
 */
#include "mem.h"

#define HEAP_ALIGN 16
#define HEAP_MAGIC 0x4E4F564148454150ULL

struct block {
    size_t size;        /* payload bytes */
    struct block *prev; /* previous block in memory */
    uint64_t magic;
    uint64_t used;
};

_Static_assert(sizeof(struct block) % HEAP_ALIGN == 0, "header alignment");

static uint8_t *heap_start, *heap_end;

static struct block *next_block(struct block *b)
{
    uint8_t *n = (uint8_t *)(b + 1) + b->size;
    return n < heap_end ? (struct block *)n : NULL;
}

void heap_init(void *base, size_t size)
{
    uintptr_t start = ((uintptr_t)base + HEAP_ALIGN - 1) & ~(uintptr_t)15;
    uintptr_t end = ((uintptr_t)base + size) & ~(uintptr_t)15;
    heap_start = (uint8_t *)start;
    heap_end = (uint8_t *)end;

    struct block *b = (struct block *)heap_start;
    b->size = (size_t)(heap_end - heap_start) - sizeof(*b);
    b->prev = NULL;
    b->magic = HEAP_MAGIC;
    b->used = 0;
}

void *kmalloc(size_t size)
{
    if (!size || size > (size_t)(heap_end - heap_start))
        return NULL;
    size = (size + HEAP_ALIGN - 1) & ~(size_t)(HEAP_ALIGN - 1);

    for (struct block *b = (struct block *)heap_start; b; b = next_block(b)) {
        if (b->used || b->size < size)
            continue;
        if (b->size >= size + sizeof(*b) + HEAP_ALIGN) {
            struct block *rest = (struct block *)((uint8_t *)(b + 1) + size);
            rest->size = b->size - size - sizeof(*b);
            rest->prev = b;
            rest->magic = HEAP_MAGIC;
            rest->used = 0;
            b->size = size;
            struct block *after = next_block(rest);
            if (after)
                after->prev = rest;
        }
        b->used = 1;
        return b + 1;
    }
    return NULL;
}

void *kzalloc(size_t size)
{
    void *p = kmalloc(size);
    if (p)
        memset(p, 0, size);
    return p;
}

/* Merge b->next into b. */
static void absorb_next(struct block *b)
{
    struct block *n = next_block(b);
    b->size += sizeof(*n) + n->size;
    n->magic = 0;
    struct block *after = next_block(b);
    if (after)
        after->prev = b;
}

bool kfree(void *p)
{
    if (!p)
        return true;
    uint8_t *u = p;
    if (u < heap_start + sizeof(struct block) || u >= heap_end ||
        (uintptr_t)u % HEAP_ALIGN)
        return false;
    struct block *b = (struct block *)p - 1;
    if (b->magic != HEAP_MAGIC || !b->used)
        return false;

    b->used = 0;
    struct block *n = next_block(b);
    if (n && !n->used)
        absorb_next(b);
    if (b->prev && !b->prev->used)
        absorb_next(b->prev);
    return true;
}

void heap_get_stats(struct heap_stats *out)
{
    *out = (struct heap_stats){0, 0, 0, 0};
    out->total = (size_t)(heap_end - heap_start);
    for (struct block *b = (struct block *)heap_start; b; b = next_block(b)) {
        out->blocks++;
        if (b->used)
            out->used += b->size;
        else if (b->size > out->largest_free)
            out->largest_free = b->size;
    }
}

bool heap_check(void)
{
    struct block *prev = NULL;
    uint8_t *expect = heap_start;
    while (expect < heap_end) {
        struct block *b = (struct block *)expect;
        if (b->magic != HEAP_MAGIC || b->prev != prev)
            return false;
        if (b->size > (size_t)(heap_end - expect) - sizeof(*b))
            return false;
        expect += sizeof(*b) + b->size;
        prev = b;
    }
    return expect == heap_end;
}
