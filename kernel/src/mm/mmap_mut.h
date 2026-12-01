#ifndef MM_MMAP_MUT_H
#define MM_MMAP_MUT_H

#include <opal/mm/map.h>

struct mmap_mut {
    struct mmap_entry *entries;
    uint32_t length;
};

bool mmap_add_entry(struct mmap_mut *mmap, struct memrange to_insert, mmap_entry_type_t type);

#endif
