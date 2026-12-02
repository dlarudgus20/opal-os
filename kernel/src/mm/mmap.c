#include <stdckdint.h>

#include <kc/kassert.h>
#include <kc/string.h>

#include <opal/klog.h>
#include <opal/mm/mmap.h>
#include <opal/mm/tmpalloc.h>

#include <opal/platform/boot/bootinfo.h>

#include "mmap_mut.h"

static struct mmap_entry g_entries[MAX_MMAP_ENTRIES];
struct mmap g_mmap;

void mmap_create_mut(struct mmap_mut *mut, struct tmpalloc *ta) {
    const struct bootinfo_mmap *mmap = bootinfo_get_mmap();
    if (mmap->entries == NULL) {
        panic("mm: boot mmap is not available");
    }

    const struct bootinfo_memlayout *memlayout = bootinfo_get_memlayout();

    mut->entries = g_entries;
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

    struct memrange kernel_range;
    if (memrange_containing_page(memlayout->kernel.begin, memlayout->kernel.end, &kernel_range)) {
        if (!mmap_add_entry(mut, kernel_range, MMAP_ENTRY_RESERVED)) {
            panic("mm: boot mmap is too large");
        }
    }

    struct bootinfo_memlayout_entry boot_ea = memlayout->early_accessible;
    struct memrange early_accessible;
    if (!memrange_covered_page(boot_ea.begin, boot_ea.end, &early_accessible)) {
        panic("mm: invalid boot memlayout");
    }
    tmpalloc_init(ta, mut, early_accessible);
}

void mmap_finalize_mut(struct mmap_mut *mut) {
    g_mmap.entries = mut->entries;
    g_mmap.length = mut->length;
}

const struct mmap *mmap_get(void) {
    return &g_mmap;
}
