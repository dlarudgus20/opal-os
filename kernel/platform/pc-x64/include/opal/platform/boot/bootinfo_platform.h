#ifndef OPAL_PLATFORM_BOOT_BOOTINFO_PLATFORM_H
#define OPAL_PLATFORM_BOOT_BOOTINFO_PLATFORM_H

#include <opal/attributes.h>
#include <opal/mm/types.h>

struct PACKED bootinfo_rsdp {
    char signature[8];
    uint8_t checksum;
    char oem_id[6];
    uint8_t revision;
    uint32_t rsdt_addr;
};

struct PACKED bootinfo_xsdp {
    struct bootinfo_rsdp base;
    uint32_t length;
    uint64_t xsdt_addr;
    uint8_t ext_checksum;
    uint8_t reserved[3];
};

struct bootinfo_platform {
    struct bootinfo_rsdp rsdp;
    bool is_rsdp_present;

    struct bootinfo_xsdp xsdp;
    bool is_xsdp_present;
};

[[nodiscard]] const struct bootinfo_platform *bootinfo_platform_get(void);

#endif
