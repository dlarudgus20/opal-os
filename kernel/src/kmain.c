#include <opal/kmain.h>
#include <opal/klog.h>
#include <opal/test.h>

#include <opal/platform/asm.h>
#include <opal/platform/boot/boot.h>

#include <opal/mm/map.h>
#include <opal/platform/boot/bootinfo.h>
#include <opal/platform/drivers/uart.h>

static void print_mmap(const struct mmap *mmap) {
    for (uint32_t i = 0; i < mmap->length; i++) {
        const struct mmap_entry *entry = &mmap->entries[i];

        phys_addr_t end = entry->addr + entry->len;
        if (entry->addr <= end) {
            kinfo("  [%#018" PRIphys ", %#018" PRIphys ") %s", entry->addr, end,
                mmap_entry_type_str(entry->type));
        } else {
            kinfo("  [%#018" PRIphys ", %#018" PRIphys "] %s", entry->addr, PHYS_ADDR_MAX,
                mmap_entry_type_str(entry->type));
        }
    }
}

void kmain(void) {
    klog_init();
    uart_init();
    boot_init();

    print_mmap(bootinfo_get_mmap());

    test_run();

    while (1) {
        wait_for_interrupt();
    }
}
