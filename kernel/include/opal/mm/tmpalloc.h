#ifndef OPAL_MM_TMPALLOC_H
#define OPAL_MM_TMPALLOC_H

#include <opal/mm/memrange.h>

struct mmap_mut;

struct tmpalloc {
    struct mmap_mut *mut;
    struct memrange allowed;
};

void tmpalloc_init(struct tmpalloc *ta, struct mmap_mut *mut, struct memrange allowed);
bool tmpalloc_alloc_page(struct tmpalloc *ta, phys_addr_t *out);

#endif
