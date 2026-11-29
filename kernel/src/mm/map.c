#include <opal/mm/map.h>

void mm_map_init(void) {}

const char *mm_sec_entry_type_str(mmap_entry_type_t type) {
    switch (type) {
        case MM_SEC_ENTRY_METADATA:
            return "Metadata";
        case MM_SEC_ENTRY_RESERVED:
            return "Reserved";
        case MM_SEC_ENTRY_USABLE:
            return "Usable";
        default:
            return "(unknown)";
    }
}
