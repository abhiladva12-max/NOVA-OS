/* Bitmap physical page allocator. A set bit means "in use or not RAM". */
#include "mem.h"

static uint8_t bitmap[PMM_MAX_FRAMES / 8];
static uint8_t usable[PMM_MAX_FRAMES / 8]; /* frames that are real RAM */
static uint64_t total_frames, free_frames, search_hint;

static bool get_bit(const uint8_t *map, uint64_t f)
{
    return map[f / 8] & (1u << (f % 8));
}

static void put_bit(uint8_t *map, uint64_t f, bool v)
{
    if (v)
        map[f / 8] |= 1u << (f % 8);
    else
        map[f / 8] &= ~(1u << (f % 8));
}

void pmm_init(void)
{
    memset(bitmap, 0xFF, sizeof(bitmap));
    memset(usable, 0, sizeof(usable));
    total_frames = free_frames = search_hint = 0;
}

void pmm_add_region(uint64_t base, uint64_t len)
{
    /* round inwards: only whole pages are usable */
    uint64_t first = (base + PAGE_SIZE - 1) / PAGE_SIZE;
    uint64_t end = (base + len) / PAGE_SIZE;
    if (end > PMM_MAX_FRAMES)
        end = PMM_MAX_FRAMES;
    for (uint64_t f = first; f < end; f++) {
        if (f == 0 || get_bit(usable, f)) /* page 0 is never handed out */
            continue;
        put_bit(usable, f, true);
        put_bit(bitmap, f, false);
        total_frames++;
        free_frames++;
    }
}

void pmm_reserve(uint64_t base, uint64_t len)
{
    /* round outwards: touch a page, reserve all of it */
    uint64_t first = base / PAGE_SIZE;
    uint64_t end = (base + len + PAGE_SIZE - 1) / PAGE_SIZE;
    if (end > PMM_MAX_FRAMES)
        end = PMM_MAX_FRAMES;
    for (uint64_t f = first; f < end; f++) {
        put_bit(usable, f, false); /* reserved pages can never be freed */
        if (!get_bit(bitmap, f)) {
            put_bit(bitmap, f, true);
            free_frames--;
        }
    }
}

static uint64_t find_run(uint64_t from, uint64_t to, size_t count)
{
    size_t run = 0;
    for (uint64_t f = from; f < to; f++) {
        run = get_bit(bitmap, f) ? 0 : run + 1;
        if (run == count)
            return f - count + 1;
    }
    return 0;
}

uint64_t pmm_alloc_pages(size_t count)
{
    if (!count || count > free_frames)
        return 0;
    uint64_t start = find_run(search_hint, PMM_MAX_FRAMES, count);
    if (!start)
        start = find_run(1, PMM_MAX_FRAMES, count);
    if (!start)
        return 0;
    for (uint64_t f = start; f < start + count; f++)
        put_bit(bitmap, f, true);
    free_frames -= count;
    search_hint = start + count;
    return start * PAGE_SIZE;
}

bool pmm_free_pages(uint64_t phys, size_t count)
{
    uint64_t first = phys / PAGE_SIZE;
    if (phys % PAGE_SIZE || !count || first >= PMM_MAX_FRAMES ||
        count > PMM_MAX_FRAMES - first)
        return false;
    for (uint64_t f = first; f < first + count; f++)
        if (!get_bit(usable, f) || !get_bit(bitmap, f))
            return false; /* reserved, not RAM, or already free */
    for (uint64_t f = first; f < first + count; f++)
        put_bit(bitmap, f, false);
    free_frames += count;
    if (first < search_hint)
        search_hint = first;
    return true;
}

uint64_t pmm_total_count(void) { return total_frames; }
uint64_t pmm_free_count(void) { return free_frames; }
