#include <kc/string.h>

#include <opal/klog.h>
#include <opal/mm/vmap.h>

#include <opal/platform/asm.h>
#include <opal/platform/boot/bootinfo_platform.h>
#include <opal/platform/drivers/acpi.h>

struct PACKED acpi_rsdt {
    struct acpi_sdt_header header;
    uint32_t entries[];
};

struct PACKED acpi_xsdt {
    struct acpi_sdt_header header;
    uint64_t entries[];
};

static struct acpi_info g_info;

static bool validate_checksum(const void *ptr, size_t size) {
    const unsigned char *p = ptr;
    unsigned char sum = 0;
    for (size_t i = 0; i < size; i++) {
        sum += p[i];
    }
    return sum == 0;
}

static const void *vmap_sdt(phys_addr_t pa, struct span *vmap_span) {
    const struct acpi_sdt_header *header = mm_vmap_alloc(pa, pa + sizeof(*header), vmap_span);
    if (!header) {
        return NULL;
    }

    uint32_t len = header->length;
    mm_vmap_free(*vmap_span);
    if (len < sizeof(*header)) {
        return NULL;
    }

    const void *sdt = mm_vmap_alloc(pa, pa + len, vmap_span);
    if (!sdt) {
        return NULL;
    }

    if (!validate_checksum(sdt, len)) {
        mm_vmap_free(*vmap_span);
        return NULL;
    }

    return sdt;
}

static bool parse_madt(const struct acpi_madt *madt, struct span *vmap_span) {
    if (g_info.madt) {
        kerror("acpi: multiple madt ignored");
        mm_vmap_free(*vmap_span);
    }

    g_info.madt = madt;
    return true;
}

static bool parse_sdt(phys_addr_t pa) {
    struct span span;
    const struct acpi_sdt_header *header = vmap_sdt(pa, &span);
    if (!header) {
        return false;
    }

    bool ret = true;
    if (memcmp(header->signature, "APIC", 4) == 0) {
        ret = parse_madt((const struct acpi_madt *)header, &span);
    } else {
        mm_vmap_free(span);
    }
    return ret;
}

static bool check_rsdp_base(const struct bootinfo_rsdp *rsdp) {
    if (memcmp(rsdp->signature, "RSD PTR ", 8) != 0) {
        return false;
    }
    if (!validate_checksum(rsdp, sizeof(*rsdp))) {
        return false;
    }
    return true;
}

static void parse_rsdp(const struct bootinfo_rsdp *rsdp) {
    if (!check_rsdp_base(rsdp) || rsdp->revision >= 2) {
        kerror("acpi: invalid rsdp");
        return;
    }

    struct span span;
    const struct acpi_rsdt *rsdt = vmap_sdt(rsdp->rsdt_addr, &span);
    if (!rsdt) {
        kerror("acpi: cannot parse rsdt");
        return;
    }

    for (uint32_t i = 0; sizeof(*rsdt) + i * sizeof(rsdt->entries[0]) < rsdt->header.length; i++) {
        if (!parse_sdt(rsdt->entries[i])) {
            kerror("acpi: cannot parse sdt #%d", i);
        }
    }

    mm_vmap_free(span);
}

static void parse_xsdp(const struct bootinfo_xsdp *xsdp) {
    if (!check_rsdp_base(&xsdp->base) || !validate_checksum(xsdp, sizeof(*xsdp))
        || xsdp->base.revision < 2) {
        kerror("acpi: invalid xsdp");
        return;
    }

    struct span span;
    const struct acpi_xsdt *xsdt = vmap_sdt(xsdp->xsdt_addr, &span);
    if (!xsdt) {
        kerror("acpi: cannot parse xsdt");
        return;
    }

    for (uint32_t i = 0; sizeof(*xsdt) + i * sizeof(xsdt->entries[0]) < xsdt->header.length; i++) {
        if (!parse_sdt(xsdt->entries[i])) {
            kerror("acpi: cannot parse sdt #%d", i);
        }
    }

    mm_vmap_free(span);
}

void acpi_init(void) {
    const struct bootinfo_platform *pinfo = bootinfo_platform_get();
    if (pinfo->is_xsdp_present) {
        parse_xsdp(&pinfo->xsdp);
    } else if (pinfo->is_rsdp_present) {
        parse_rsdp(&pinfo->rsdp);
    } else {
        kerror("acpi: no bootloader-provided rsdp");
    }
}

const struct acpi_info *acpi_get(void) {
    return &g_info;
}
