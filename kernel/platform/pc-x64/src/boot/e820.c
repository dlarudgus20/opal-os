#include <stdckdint.h>

#include <kc/stdlib.h>
#include <kc/kassert.h>

#include <opal/klog.h>
#include <opal/mm/mmap.h>

#include "e820.h"

#define MAX_INPUTS (MAX_MMAP_ENTRIES / 2)
#define MB_NOT_A_MEMTYPE 0

struct change_point {
    phys_addr_t addr;
    uint32_t index;
};

static struct mb_mmap_entry g_original[MAX_INPUTS];
static uint32_t g_original_len = 0;

static struct bootinfo_mmap_entry g_sanitized[MAX_MMAP_ENTRIES];
static uint32_t g_sanitized_len = 0;

static struct change_point g_change_points[MAX_MMAP_ENTRIES];
static uint32_t g_change_points_len = 0;

static uint32_t g_overlaps[MAX_INPUTS];
static uint32_t g_overlaps_len = 0;

static struct bootinfo_mmap g_sanitized_mmap;

static int compare_memtype(mb_uint32_t type1, mb_uint32_t type2) {
    return (type1 > type2) - (type1 < type2);
}

bool bootinfo_e820_push(const struct mb_mmap_entry *entry) {
    if (g_sanitized_mmap.entries != NULL) {
        panic("bootinfo: e820: push after sanitize");
    }
    if (entry->len == 0) {
        return true;
    }
    if (g_original_len >= MAX_INPUTS) {
        return false;
    }
    g_original[g_original_len++] = *entry;
    return true;
}

static void sanitized_push(const struct bootinfo_mmap_entry *entry) {
    if (g_sanitized_len >= MAX_MMAP_ENTRIES) {
        panic("bootinfo: e820: sanitized entries overflow");
    }
    g_sanitized[g_sanitized_len++] = *entry;
}

static void overlaps_push(uint32_t entry) {
    if (g_overlaps_len >= MAX_INPUTS) {
        panic("bootinfo: e820: overlaps overflow");
    }
    g_overlaps[g_overlaps_len++] = entry;
}

static void overlaps_swap_remove(uint32_t index) {
    g_overlaps[index] = g_overlaps[g_overlaps_len - 1];
    g_overlaps_len--;
}

static bool cp_is_start(const struct change_point *cp) {
    struct mb_mmap_entry *entry = &g_original[cp->index];
    return cp->addr == entry->addr;
}

static int compare_cp(const void *a, const void *b) {
    const struct change_point *ca = a;
    const struct change_point *cb = b;
    const int addr_order = (ca->addr > cb->addr) - (ca->addr < cb->addr);
    if (addr_order != 0) {
        return addr_order;
    }
    // At equal addresses, process starts before ends to keep touching ranges active.
    return cp_is_start(cb) - cp_is_start(ca);
}

static void create_change_points(void) {
    g_change_points_len = 0;

    for (uint32_t idx = 0; idx < g_original_len; idx++) {
        phys_addr_t end;
        if (ckd_add(&end, g_original[idx].addr, g_original[idx].len)) {
            kerror("bootinfo: e820: invalid entry length: addr=%" PRIphys "x, len=%" PRIphys
                   ", type=%d",
                g_original[idx].addr, g_original[idx].len, g_original[idx].type);
            continue;
        }

        if (g_change_points_len + 1 >= MAX_MMAP_ENTRIES) {
            panic("bootinfo: e820: change points overflow");
        }
        g_change_points[g_change_points_len++] =
            (struct change_point){ .addr = g_original[idx].addr, .index = idx };
        g_change_points[g_change_points_len++] = (struct change_point){ .addr = end, .index = idx };
    }

    qsort(g_change_points, g_change_points_len, sizeof(struct change_point), compare_cp);
}

static int find_overlap_for_cp(const struct change_point *cp) {
    for (uint32_t idx = 0; idx < g_overlaps_len; idx++) {
        if (g_overlaps[idx] == cp->index) {
            return idx;
        }
    }
    return -1;
}

static mb_uint32_t normalize_memtype(mb_uint32_t type) {
    if (type == 0) {
        return MULTIBOOT_MEMORY_RESERVED;
    }
    return type;
}

static mb_uint32_t find_overlap_preferred_type(void) {
    if (g_overlaps_len == 0) {
        return MB_NOT_A_MEMTYPE;
    }

    mb_uint32_t preferred_type = MB_NOT_A_MEMTYPE;
    for (uint32_t idx = 0; idx < g_overlaps_len; idx++) {
        mb_uint32_t my_type = normalize_memtype(g_original[g_overlaps[idx]].type);
        if (idx == 0 || compare_memtype(my_type, preferred_type) > 0) {
            preferred_type = my_type;
        }
    }

    return preferred_type;
}

static void parse_change_points(void) {
    g_sanitized_len = 0;
    g_overlaps_len = 0;

    mb_uint32_t last_type = MB_NOT_A_MEMTYPE;
    phys_addr_t last_addr = 0;

    for (uint32_t idx = 0; idx < g_change_points_len; idx++) {
        struct change_point *cp = &g_change_points[idx];

        if (cp_is_start(cp)) {
            overlaps_push(cp->index);
        } else {
            int index = find_overlap_for_cp(cp);
            if (index < 0) {
                panic("bootinfo: e820: overlaps broken");
            }
            overlaps_swap_remove(index);
        }

        mb_uint32_t current_type = find_overlap_preferred_type();
        if (last_type != current_type) {
            if (last_type != MB_NOT_A_MEMTYPE && cp->addr > last_addr) {
                sanitized_push(&(struct bootinfo_mmap_entry){
                    .addr = last_addr,
                    .len = cp->addr - last_addr,
                    .type = last_type,
                });
            }
            last_addr = cp->addr;
            last_type = current_type;
        }
    }
}

void bootinfo_e820_sanitize(void) {
    create_change_points();
    parse_change_points();

    g_sanitized_mmap.entries = g_sanitized;
    g_sanitized_mmap.length = g_sanitized_len;
}

const struct bootinfo_mmap *bootinfo_e820_get_sanitized(void) {
    return &g_sanitized_mmap;
}
