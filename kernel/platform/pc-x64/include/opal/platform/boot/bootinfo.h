#ifndef OPAL_PLATFORM_BOOT_BOOTINFO_H
#define OPAL_PLATFORM_BOOT_BOOTINFO_H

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

struct bootinfo_memlayout_entry {
    phys_addr_t begin;
    phys_addr_t end;
};

struct bootinfo_memlayout {
    struct bootinfo_memlayout_entry kernel;
    struct bootinfo_memlayout_entry early_accessible;
    const struct bootinfo_memlayout_entry *reserved_areas;
    uint32_t reserved_areas_len;
};

struct bootinfo_mmap_entry {
    phys_addr_t addr;
    phys_size_t len;
    bootinfo_mmap_entry_type_t type;
};

struct bootinfo_mmap {
    struct bootinfo_mmap_entry *entries;
    uint32_t length;
};

struct bootinfo_fb {
    phys_addr_t addr;
    uint32_t pitch;
    uint32_t width;
    uint32_t height;
    uint8_t bpp;
};

struct bootinfo_module {
    phys_addr_t begin;
    phys_addr_t end;
    char name[MAX_BOOT_MODULE_NAME];
};

struct bootinfo_module_list {
    const struct bootinfo_module *modules;
    uint32_t len;
};

void bootinfo_init(void);

const struct bootinfo_memlayout *bootinfo_get_memlayout(void);
const char *bootinfo_get_cmdline(void);
const struct bootinfo_module_list *bootinfo_get_modules(void);
const struct bootinfo_mmap *bootinfo_get_mmap(void);
const struct bootinfo_fb *bootinfo_get_fb(void);

[[nodiscard]] const char *bootinfo_mmap_entry_type_str(bootinfo_mmap_entry_type_t type);

// linker script
extern char __kernel_start_lma[];
extern char __kernel_end_lma[];

#endif
