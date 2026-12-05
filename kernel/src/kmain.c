#include <opal/kmain.h>
#include <opal/klog.h>
#include <opal/kargs.h>
#include <opal/test.h>
#include <opal/mm/mm.h>

#include <opal/platform/asm.h>
#include <opal/platform/platform.h>

#include <opal/mm/mmap.h>
#include <opal/mm/page.h>
#include <opal/platform/boot/bootinfo.h>
#include <opal/platform/mm/ptbl.h>

static void print_boot_mmap(const struct bootinfo_mmap *mmap) {
    kinfo("e820 map:");
    for (uint32_t i = 0; i < mmap->length; i++) {
        const struct bootinfo_mmap_entry *entry = &mmap->entries[i];

        if (entry->addr <= entry->addr + entry->len) {
            kinfo(" [0x%016" PRIphys ", 0x%016" PRIphys ") %s", entry->addr,
                entry->addr + entry->len, bootinfo_mmap_entry_type_str(entry->type));
        } else {
            kinfo(" [0x%016" PRIphys ", 0x%016" PRIphys "] %s", entry->addr, PHYS_ADDR_MAX,
                bootinfo_mmap_entry_type_str(entry->type));
        }
    }
}

static void print_mmap(const struct mmap *mmap) {
    kinfo("memory map:");
    for (uint32_t i = 0; i < mmap->length; i++) {
        const struct mmap_entry *entry = &mmap->entries[i];

        if (entry->range.end != 0) {
            kinfo(" [0x%016" PRIphys ", 0x%016" PRIphys ") %s", entry->range.start,
                entry->range.end, mmap_entry_type_str(entry->type));
        } else {
            kinfo(" [0x%016" PRIphys ", 0x%016" PRIphys "] %s", entry->range.start, PHYS_ADDR_MAX,
                mmap_entry_type_str(entry->type));
        }
    }
}

void kmain(void) {
    klog_init();
    platform_init();
    kargs_init();
    mm_init();

    print_boot_mmap(bootinfo_get_mmap());
    print_mmap(mmap_get());
    mm_pages_print_all();

    test_run();

    while (1) {
        wait_for_interrupt();
    }
}
