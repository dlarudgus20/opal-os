#ifndef MM_MMAP_MUT_H
#define MM_MMAP_MUT_H

#include <opal/mm/mmap.h>

struct tmpalloc;

struct mmap_mut {
    struct mmap_entry *entries;
    uint32_t length;
};

// mmap.c
void mmap_create_mut(struct mmap_mut *mut, struct tmpalloc *ta);
void mmap_finalize_mut(struct mmap_mut *mut);

// mmap_mut.c
bool mmap_find_usable(struct mmap_mut *mmap, struct memrange range, phys_addr_t *out);
bool mmap_add_entry(struct mmap_mut *mmap, struct memrange to_insert, mmap_entry_type_t type);

#endif
