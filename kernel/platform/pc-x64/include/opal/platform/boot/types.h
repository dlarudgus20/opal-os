#ifndef OPAL_PLATFORM_BOOT_TYPES_H
#define OPAL_PLATFORM_BOOT_TYPES_H

#define MAX_BOOT_CMDLINE 1024
#define MAX_BOOT_MODULE_NAME 64

#include <opal/mm/types.h>

typedef uint32_t bootinfo_mmap_entry_type_t;

enum {
    PLATFORM_MMAP_ENTRY_USABLE = 1,
    PLATFORM_MMAP_ENTRY_RESERVED = 2,
    PLATFORM_MMAP_ENTRY_ACPI = 3,
    PLATFORM_MMAP_ENTRY_NVS = 4,
    PLATFORM_MMAP_ENTRY_BAD = 5,
};

#endif
