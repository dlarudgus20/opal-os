#ifndef OPAL_MM_MAP_H
#define OPAL_MM_MAP_H

#include <stddef.h>

#include <opal/mm/memrange.h>

#define MAX_MMAP_ENTRIES 256

enum {
    // boot mmap should report useable memory areas as this type.
    MMAP_ENTRY_USABLE = 1,

    // other mmap_entry types kernel manages
    MMAP_ENTRY_RESERVED = 2,
    MMAP_ENTRY_TMPALLOC = 3,
};

struct mmap_entry {
    struct memrange range;
    mmap_entry_type_t type;
};

struct mmap {
    const struct mmap_entry *entries;
    uint32_t length;
};

const struct mmap *mmap_get(void);

#endif
