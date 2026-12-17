#include <opal/klog.h>
#include <opal/mm/vmap.h>

#include <opal/platform/asm.h>
#include <opal/platform/cpuid.h>
#include <opal/platform/msr.h>
#include <opal/platform/drivers/apic.h>
#include <opal/platform/drivers/acpi.h>

#define LAPIC_REG_ID            0x020
#define LAPIC_REG_VERSION       0x030
#define LAPIC_REG_TPR           0x080
#define LAPIC_REG_APR           0x090
#define LAPIC_REG_PPR           0x0a0
#define LAPIC_REG_EOI           0x0b0
#define LAPIC_REG_RRD           0x0c0
#define LAPIC_REG_LDR           0x0d0
#define LAPIC_REG_DFR           0x0e0
#define LAPIC_REG_SVR           0x0f0
#define LAPIC_REG_ISR           0x100
#define LAPIC_REG_TMR           0x180
#define LAPIC_REG_IRR           0x200
#define LAPIC_REG_ERR           0x280
#define LAPIC_REG_LVT_CMCI      0x2f0
#define LAPIC_REG_ICR           0x300
#define LAPIC_REG_LVT_TR        0x320
#define LAPIC_REG_LVT_TSR       0x330
#define LAPIC_REG_LVT_PMCR      0x340
#define LAPIC_REG_LVT_LINIT0    0x350
#define LAPIC_REG_LVT_LINIT1    0x360
#define LAPIC_REG_LVT_ERR       0x370
#define LAPIC_REG_TIMER_ICR     0x380
#define LAPIC_REG_TIMER_CCR     0x390
#define LAPIC_REG_TIMER_DCR     0x3e0

#define LAPIC_SVR_EN            (1 << 8)
#define LAPIC_LVT_MASKED        (1 << 16)

#define IOAPIC_IOREGSEL         0x00
#define IOAPIC_IOREGWIN         0x10

#define IOAPIC_REG_ID           0x00
#define IOAPIC_REG_VERSION      0x01
#define IOAPIC_REG_ARB          0x02
#define IOAPIC_REG_REDTBL       0x10

#define IOAPIC_RTE_MASK         (1 << 16)

#define PIC_MASTER_DATA         0x21
#define PIC_SLAVE_DATA          0xa1

#define VECTOR_SPURIOUS         0xff
#define VECTOR_ERROR            0xfe

#define MAX_IOAPIC 64

struct ioapic {
    uint8_t id;
    uint32_t addr;
    uint32_t gsi_base;
    uint32_t pins;

    volatile unsigned char *mmio;
};

static volatile unsigned char *g_lapic_base;
static struct ioapic g_ioapic[MAX_IOAPIC];
static uint32_t g_ioapic_length;

[[nodiscard]] static uint32_t lapic_read(uint32_t reg) {
    return *(volatile uint32_t *)(g_lapic_base + reg);
}

static void lapic_write(uint32_t reg, uint32_t value) {
    *(volatile uint32_t *)(g_lapic_base + reg) = value;
}

[[nodiscard]] static uint32_t ioapic_read(struct ioapic *ioapic, uint32_t reg) {
    *(volatile uint32_t *)(ioapic->mmio + IOAPIC_IOREGSEL) = reg;
    return *(volatile uint32_t *)(ioapic->mmio + IOAPIC_IOREGWIN);
}

static void ioapic_write(struct ioapic *ioapic, uint32_t reg, uint32_t value) {
    *(volatile uint32_t *)(ioapic->mmio + IOAPIC_IOREGSEL) = reg;
    *(volatile uint32_t *)(ioapic->mmio + IOAPIC_IOREGWIN) = value;
}

static void pic_disable(void) {
    asm_out8(PIC_MASTER_DATA, 0xff);
    asm_out8(PIC_SLAVE_DATA, 0xff);
}

static void madt_parse_lapic(const struct acpi_madt_lapic *entry) {
    kdebug(
        "apic: lapic proc=%u apic=%u flags=%u", entry->processor_uid, entry->apic_id, entry->flags);
}

static void madt_parse_ioapic(const struct acpi_madt_ioapic *entry) {
    if (g_ioapic_length >= MAX_IOAPIC) {
        kerror("apic: too many ioapic; some are ignored");
        return;
    }

    g_ioapic[g_ioapic_length++] = (struct ioapic){
        .id = entry->ioapic_id,
        .addr = entry->address,
        .gsi_base = entry->gsi_base,
        .pins = 0,
    };

    kdebug("apic: ioapic id=%u addr=%#x gsi_base=%u", entry->ioapic_id, entry->address,
        entry->gsi_base);
}

static void madt_parse_iso(const struct acpi_madt_iso *entry) {
    kdebug("apic: iso bus=%u src=%u gsi=%u flags=%u", entry->bus, entry->src, entry->gsi,
        entry->flags);
}

void parse_madt_entries(const struct acpi_madt *madt) {
    uint32_t offset = 0;
    while (offset + sizeof(*madt) < madt->header.length) {
        const struct acpi_madt_entry *entry = (const void *)&madt->entries[offset];
        const uint32_t end = offset + entry->length;
        if (end > madt->header.length) {
            kerror("apic: madt is corrupted");
            break;
        }
        kdebug("apic: madt entry '%d'", entry->type);

#define CASE_TYPE(value, type, func) \
            case (value): \
                if (entry->length < sizeof(type)) { \
                    kerror("apic: madt is corrupted"); \
                } else { \
                    (func)((const type *)entry); \
                } \
                break;

        switch (entry->type) {
            CASE_TYPE(ACPI_MADT_TYPE_LAPIC, struct acpi_madt_lapic, madt_parse_lapic)
            CASE_TYPE(ACPI_MADT_TYPE_IOAPIC, struct acpi_madt_ioapic, madt_parse_ioapic)
            CASE_TYPE(ACPI_MADT_TYPE_ISO, struct acpi_madt_iso, madt_parse_iso)
        }

#undef CASE_TYPE

        offset = end;
    }
}

static void lapic_mask_all_lvt(void) {
    const uint32_t maxlvt = (lapic_read(LAPIC_REG_VERSION) >> 16) & 0xff;

    if (maxlvt >= 3) {
        lapic_write(LAPIC_REG_LVT_ERR, LAPIC_LVT_MASKED | VECTOR_ERROR);
    }

    lapic_write(LAPIC_REG_LVT_TR, lapic_read(LAPIC_REG_LVT_TR) | LAPIC_LVT_MASKED);
    lapic_write(LAPIC_REG_LVT_LINIT0, lapic_read(LAPIC_REG_LVT_LINIT0) | LAPIC_LVT_MASKED);
    lapic_write(LAPIC_REG_LVT_LINIT1, lapic_read(LAPIC_REG_LVT_LINIT1) | LAPIC_LVT_MASKED);

    if (maxlvt >= 4) {
        lapic_write(LAPIC_REG_LVT_PMCR, lapic_read(LAPIC_REG_LVT_PMCR) | LAPIC_LVT_MASKED);
    }
    if (maxlvt >= 5) {
        lapic_write(LAPIC_REG_LVT_TSR, lapic_read(LAPIC_REG_LVT_TSR) | LAPIC_LVT_MASKED);
    }
    if (maxlvt >= 6) {
        lapic_write(LAPIC_REG_LVT_CMCI, lapic_read(LAPIC_REG_LVT_CMCI) | LAPIC_LVT_MASKED);
    }

    lapic_write(LAPIC_REG_TIMER_ICR, 0);
}

static void lapic_init(const struct acpi_madt *madt) {
    struct cpuid_info cpuid = asm_cpuid(CPUID_LEAF_GETFEATURES, 0);
    if (!(cpuid.edx & CPUID_FEAT_EDX_APIC)) {
        panic("lapic: not present");
    }

    const uint64_t msr = asm_rdmsr(IA32_APIC_BASE);
    if (msr & IA32_APIC_BASE_EXTD) {
        panic("lapic: x2apic is not supported");
    }

    const uint64_t base = msr & IA32_APIC_BASE_ADDR;
    g_lapic_base = mm_vmap_alloc(base, base + 0x1000, NULL);
    if (!g_lapic_base) {
        panic("lapic: cannot map mmio region");
    }

    if (madt->flags & ACPI_MADT_FLAG_PCAT_COMPAT) {
        pic_disable();
    }

    asm_wrmsr(IA32_APIC_BASE, msr | IA32_APIC_BASE_EN);

    lapic_mask_all_lvt();
    lapic_write(LAPIC_REG_TPR, 0);
    lapic_write(LAPIC_REG_SVR, LAPIC_SVR_EN | VECTOR_SPURIOUS);
}

static void ioapic_mask_all(struct ioapic *ioapic) {
    for (uint32_t i = 0; i < ioapic->pins; i++) {
        const uint32_t reg = IOAPIC_REG_REDTBL + i * 2;
        const uint32_t low = ioapic_read(ioapic, reg);
        ioapic_write(ioapic, reg, low | IOAPIC_RTE_MASK);
    }
}

static void ioapic_init(struct ioapic *ioapic) {
    ioapic->mmio = mm_vmap_alloc(ioapic->addr, ioapic->addr + 0x1000, NULL);
    if (!ioapic->mmio) {
        kerror("ioapic: cannot map mmio region");
        return;
    }

    const uint32_t ver = ioapic_read(ioapic, IOAPIC_REG_VERSION);
    ioapic->pins = ((ver >> 16) & 0xff) + 1;

    ioapic_mask_all(ioapic);
}

void apic_init(void) {
    const struct acpi_madt *madt = acpi_get()->madt;
    if (!madt) {
        panic("apic: madt is not present");
    }

    parse_madt_entries(madt);

    lapic_init(madt);
    for (uint32_t i = 0; i < g_ioapic_length; i++) {
        ioapic_init(g_ioapic + i);
    }
}
