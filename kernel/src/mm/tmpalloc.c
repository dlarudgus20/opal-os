#include <stdckdint.h>

#include <kc/kassert.h>

#include <opal/mm/tmpalloc.h>

#include "mmap_mut.h"

void tmpalloc_init(struct tmpalloc *ta, struct mmap_mut *mut, struct memrange allowed) {
    ta->mut = mut;
    ta->allowed = allowed;
}

bool tmpalloc_alloc_page(struct tmpalloc *ta, phys_addr_t *out) {
    phys_addr_t addr;
    if (!mmap_find_usable(ta->mut, ta->allowed, &addr)) {
        return false;
    }

    phys_addr_t end;
    if (ckd_add(&end, addr, PAGE_SIZE)) {
        end = 0;
    }

    struct memrange page = { .begin = addr, .end = end };
    if (!mmap_add_entry(ta->mut, page, MMAP_ENTRY_TMPALLOC)) {
        return false;
    }

    *out = addr;
    return true;
}
