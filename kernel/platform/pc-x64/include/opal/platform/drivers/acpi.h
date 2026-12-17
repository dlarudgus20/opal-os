#ifndef OPAL_PLATFORM_DRIVERS_ACPI_H
#define OPAL_PLATFORM_DRIVERS_ACPI_H

#include <stdint.h>

#include <opal/attributes.h>

struct PACKED acpi_sdt_header {
    char signature[4];
    uint32_t length;
    uint8_t revision;
    uint8_t checksum;
    char oem_id[6];
    char oem_table_id[8];
    uint32_t oem_revision;
    uint32_t creator_id;
    uint32_t creator_revision;
};

#define ACPI_MADT_FLAG_PCAT_COMPAT  1
#define ACPI_MADT_TYPE_LAPIC        0
#define ACPI_MADT_TYPE_IOAPIC       1
#define ACPI_MADT_TYPE_ISO          2
#define ACPI_MADT_TYPE_NMI_SRC      3
#define ACPI_MADT_TYPE_LAPIC_NMI    4
#define ACPI_MADT_TYPE_LAPIC_AO     5

struct PACKED acpi_madt_entry {
    uint8_t type;
    uint8_t length;
};

struct PACKED acpi_madt_lapic {
    struct acpi_madt_entry header;
    uint8_t processor_uid;
    uint8_t apic_id;
    uint32_t flags;
};

struct PACKED acpi_madt_ioapic {
    struct acpi_madt_entry header;
    uint8_t ioapic_id;
    uint8_t reserved;
    uint32_t address;
    uint32_t gsi_base;
};

struct PACKED acpi_madt_iso {
    struct acpi_madt_entry header;
    uint8_t bus;
    uint8_t src;
    uint32_t gsi;
    uint16_t flags;
};

struct PACKED acpi_madt {
    struct acpi_sdt_header header;
    uint32_t local_apic_addr;
    uint32_t flags;
    unsigned char entries[];
};

struct acpi_info {
    const struct acpi_madt *madt;
};

void acpi_init(void);
const struct acpi_info *acpi_get(void);

#endif
