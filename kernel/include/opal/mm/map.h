#ifndef OPAL_MM_MAP_H
#define OPAL_MM_MAP_H

#include <stddef.h>

#include <opal/mm/types.h>

#define MAX_MMAP_ENTRIES 128

enum {
    MM_SEC_ENTRY_METADATA,
    MM_SEC_ENTRY_RESERVED,
    MM_SEC_ENTRY_USABLE,
};

struct tmpalloc;

struct mmap_entry {
    phys_addr_t addr;
    phys_size_t len;
    mmap_entry_type_t type;
};

struct mmap {
    struct mmap_entry *entries;
    uint32_t length;
};

void mm_map_init(void);

const char *mm_sec_entry_type_str(mmap_entry_type_t type);

#endif
