/* Parsed copy of the Multiboot2 boot information. */
#pragma once
#include "klib.h"

#define MB2_BOOT_MAGIC 0x36D76289u
#define BOOT_MAX_REGIONS 64

struct mem_region {
    uint64_t base, length;
    uint32_t type; /* 1 = usable RAM */
};

struct boot_info {
    struct mem_region regions[BOOT_MAX_REGIONS];
    int region_count;
    uint64_t fb_addr;
    uint32_t fb_pitch, fb_width, fb_height;
    uint8_t fb_bpp, fb_type, fb_red_pos;
    uint32_t info_size;
};

bool mb2_parse(const void *info, struct boot_info *out);
