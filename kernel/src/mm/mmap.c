#include <stdckdint.h>

#include <kc/kassert.h>
#include <kc/string.h>

#include <opal/klog.h>
#include <opal/mm/mmap.h>

#include <opal/platform/boot/bootinfo.h>
#include <opal/platform/mm/layout.h>

#include "mmap_mut.h"

static struct mmap_entry g_entries[MAX_MMAP_ENTRIES];
static struct mmap g_mmap;

static struct mmap_entry g_entries_mut[MAX_MMAP_ENTRIES];
static struct mmap_mut g_mmap_mut;

static void copy_from_mut(void) {
    memcpy(g_entries, g_entries_mut, g_mmap_mut.length * sizeof(g_entries[0]));
    g_mmap.entries = g_entries;
    g_mmap.length = g_mmap_mut.length;
}

struct mmap_mut *mmap_create_mut(void) {
    const struct bootinfo_mmap *const mmap = bootinfo_get_mmap();
    if (mmap->entries == NULL) {
        panic("mm: boot mmap is not available");
    }

    const struct bootinfo_memlayout *const memlayout = bootinfo_get_memlayout();

    struct mmap_mut *const mut = &g_mmap_mut;
    mut->entries = g_entries_mut;
    mut->length = 0;

    for (uint32_t i = 0; i < mmap->length; i++) {
        const struct bootinfo_mmap_entry *src = &mmap->entries[i];
        if (src->len == 0 || src->type != MMAP_ENTRY_USABLE) {
            continue;
        }

        phys_addr_t end;
        struct memrange range;
        if (ckd_add(&end, src->addr, src->len)) {
            end = 0;
        }
        if (!memrange_covered_page(src->addr, end, &range)) {
            continue;
        }

        if (!mmap_add_entry(mut, range, src->type)) {
            panic("mm: boot mmap is too large");
        }
    }

    for (uint32_t i = 0; i < memlayout->reserved_areas_len; i++) {
        const struct bootinfo_memlayout_entry *reserved = &memlayout->reserved_areas[i];

        struct memrange range;
        if (!memrange_containing_page(reserved->begin, reserved->end, &range)) {
            continue;
        }

        if (!mmap_add_entry(mut, range, MMAP_ENTRY_RESERVED)) {
            panic("mm: boot mmap is too large");
        }
    }

    struct memrange early_accessible;
    if (!memrange_covered_page(EARLYMAP_START_PHYS, EARLYMAP_END_PHYS, &early_accessible)) {
        panic("mm: invalid boot memlayout");
    }
    mut->tmpalloc_range = early_accessible;

    copy_from_mut();
    return &g_mmap_mut;
}

void mmap_finalize_mut(void) {
    copy_from_mut();
}

const struct mmap *mmap_get(void) {
    return &g_mmap;
}
