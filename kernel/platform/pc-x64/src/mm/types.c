#include <opal/mm/mmap.h>

const char *mmap_entry_type_str(mmap_entry_type_t type) {
    switch (type) {
        case MMAP_ENTRY_USABLE:
            return "Available";
        case MMAP_ENTRY_RESERVED:
            return "Reserved";
        case MMAP_ENTRY_TMPALLOC:
            return "Early-Allocated";
        default:
            return "(unknown)";
    }
}
