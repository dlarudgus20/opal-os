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

struct mmap_mut {
    struct mmap_entry *entries;
    uint32_t length;
    struct memrange tmpalloc_range;
};

const struct mmap *mmap_get(void);

// mmap_mut.c

[[nodiscard]] bool mmap_find_usable(struct mmap_mut *mmap, struct memrange *range);
[[nodiscard]] bool mmap_add_entry(
    struct mmap_mut *mmap, struct memrange to_insert, mmap_entry_type_t type);

[[nodiscard]] size_t mmap_tmpalloc_pages(struct mmap_mut *mmap, size_t count, phys_addr_t *out);
bool mmap_extend_tmpalloc(struct mmap_mut *mmap, phys_addr_t new_end);

#endif
