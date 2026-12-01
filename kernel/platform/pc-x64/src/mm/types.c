#include <opal/mm/types.h>
#include <opal/mm/map.h>

static_assert((int)PLATFORM_MMAP_ENTRY_USABLE == (int)MMAP_ENTRY_USABLE);

const char *mmap_entry_type_str(mmap_entry_type_t type) {
    switch (type) {
        case PLATFORM_MMAP_ENTRY_USABLE:
            return "Available";
        case PLATFORM_MMAP_ENTRY_RESERVED:
            return "Reserved";
        case PLATFORM_MMAP_ENTRY_ACPI:
            return "AcpiReclaimable";
        case PLATFORM_MMAP_ENTRY_NVS:
            return "AcpiNvs";
        case PLATFORM_MMAP_ENTRY_BAD:
            return "BadRAM";
        default:
            return "(unknown)";
    }
}
