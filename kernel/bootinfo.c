#include "bootinfo.h"

static uint32_t rd32(const uint8_t *p)
{
    uint32_t v;
    memcpy(&v, p, 4);
    return v;
}

static uint64_t rd64(const uint8_t *p)
{
    uint64_t v;
    memcpy(&v, p, 8);
    return v;
}

bool mb2_parse(const void *info, struct boot_info *out)
{
    const uint8_t *base = info;
    memset(out, 0, sizeof(*out));
    out->fb_red_pos = 16;
    out->info_size = rd32(base);
    if (out->info_size < 16 || out->info_size > (1u << 20))
        return false;

    uint32_t off = 8;
    while (off + 8 <= out->info_size) {
        const uint8_t *tag = base + off;
        uint32_t type = rd32(tag), size = rd32(tag + 4);
        if (type == 0)
            break;
        if (size < 8 || size > out->info_size - off)
            return false;

        if (type == 6 && size >= 16) { /* memory map */
            uint32_t entry = rd32(tag + 8);
            if (entry < 20)
                return false;
            for (uint32_t e = 16; e + entry <= size &&
                 out->region_count < BOOT_MAX_REGIONS; e += entry) {
                struct mem_region *r = &out->regions[out->region_count++];
                r->base = rd64(tag + e);
                r->length = rd64(tag + e + 8);
                r->type = rd32(tag + e + 16);
            }
        } else if (type == 8 && size >= 31) { /* framebuffer */
            out->fb_addr = rd64(tag + 8);
            out->fb_pitch = rd32(tag + 16);
            out->fb_width = rd32(tag + 20);
            out->fb_height = rd32(tag + 24);
            out->fb_bpp = tag[28];
            out->fb_type = tag[29];
            /* RGB layout follows the 32-byte common part; keep the default
             * unless it looks sane (8-bit red channel). */
            if (out->fb_type == 1 && size >= 38 && tag[33] == 8)
                out->fb_red_pos = tag[32];
        }
        off += (size + 7) & ~7u;
    }
    return out->region_count > 0;
}
