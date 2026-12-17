#include <opal/kmain.h>
#include <opal/klog.h>
#include <opal/kargs.h>
#include <opal/test.h>
#include <opal/mm/mm.h>

#include <opal/platform/asm.h>
#include <opal/platform/platform.h>

#include <kc/stdio.h>
#include <kc/string.h>

#include <opal/mm/mmap.h>
#include <opal/mm/page.h>
#include <opal/boot/bootinfo.h>

#include <opal/platform/mm/ptbl.h>

static void print_boot_mmap(void) {
    const struct bootinfo_mmap *const mmap = bootinfo_get()->mmap;

    kinfo("e820 map:");
    for (uint32_t i = 0; i < mmap->length; i++) {
        const struct bootinfo_mmap_entry entry = mmap->entries[i];

        if (entry.addr <= entry.addr + entry.len) {
            kinfo(" [%#18" PRIphys ", %#18" PRIphys ") %d: %s", entry.addr, entry.addr + entry.len,
                entry.type, bootinfo_mmap_entry_type_str(entry.type));
        } else {
            kinfo(" [%#18" PRIphys ", %#18" PRIphys "] %d: %s", entry.addr, PHYS_ADDR_MAX,
                entry.type, bootinfo_mmap_entry_type_str(entry.type));
        }
    }
}

static void print_mmap(void) {
    const struct mmap *const mmap = mmap_get();

    kinfo("memory map:");
    for (uint32_t i = 0; i < mmap->length; i++) {
        const struct mmap_entry entry = mmap->entries[i];

        if (entry.range.end != 0) {
            kinfo(" [%#18" PRIphys ", %#18" PRIphys ") %d: %s", entry.range.start, entry.range.end,
                entry.type, mmap_entry_type_str(entry.type));
        } else {
            kinfo(" [%#18" PRIphys ", %#18" PRIphys "] %d: %s", entry.range.start, PHYS_ADDR_MAX,
                entry.type, mmap_entry_type_str(entry.type));
        }
    }
}

static void print_boot_modules(void) {
    const struct bootinfo_module_list *const list = bootinfo_get()->modules;

    kinfo("boot modules:");
    for (uint32_t i = 0; i < list->length; i++) {
        const struct bootinfo_module *const module = &list->modules[i];
        kinfo(" [%#" PRIphys ", %#" PRIphys ") '%s':", module->start, module->end, module->name);

        if (module->loaded) {
            const char *x = "0123456789abcdef";
            char buf[64];
            unsigned i = 0;
            for (phys_addr_t pa = module->start; pa < module->end; pa++) {
                if (i >= 3 * 8) {
                    buf[i++] = '.';
                    buf[i++] = '.';
                    buf[i++] = '.';
                    buf[i++] = ' ';
                    break;
                }
                unsigned char *ptr = phys_to_direct_ptr(pa);
                buf[i++] = x[*ptr >> 4];
                buf[i++] = x[*ptr & 0xf];
                buf[i++] = ' ';
            }
            if (i != 0) {
                buf[i - 1] = 0;
            }

            kinfo(" | %s", i == 0 ? "(empty)" : buf);
        } else {
            kinfo(" (not loaded)");
        }
    }
}

void kmain(void) {
    klog_init();
    platform_early_init();
    kargs_init();
    mm_init();
    platform_init();

    print_boot_mmap();
    print_mmap();
    print_boot_modules();

    test_run();

    while (1) {
        asm_wait_for_intr();
    }
}
