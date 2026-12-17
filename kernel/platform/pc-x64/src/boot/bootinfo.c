#include <stdint.h>

#include <kc/stdlib.h>
#include <kc/string.h>
#include <kc/kassert.h>

#include <opal/klog.h>
#include <opal/kmain.h>
#include <opal/mm/mmap.h>
#include <opal/boot/bootinfo.h>

#include <opal/platform/mm/layout.h>
#include <opal/platform/boot/bootinfo_platform.h>

#include "multiboot2.h"
#include "e820.h"

#define MAX_MODULE_ENTRIES 128

static const struct bootinfo_memlayout_entry g_memlayout_reserved_areas[] = {
    // low 1MB
    { .start = 0x00000000, .end = 0x00100000 },
    // kernel image
    { .start = (phys_addr_t)__kernel_start_lma, .end = (phys_addr_t)__kernel_end_lma },
};

static const struct bootinfo_memlayout g_memlayout = {
    .reserved_areas = g_memlayout_reserved_areas,
    .reserved_areas_len = countof(g_memlayout_reserved_areas),
};

// boot.asm
extern struct {
    uint32_t addr;
    uint32_t magic;
} g_boot_mb2_info;

static char g_cmdline[MAX_BOOT_CMDLINE];

static struct bootinfo_module g_module_entries[MAX_MODULE_ENTRIES];
static struct bootinfo_module_list g_modules = {
    .modules = g_module_entries,
    .length = 0,
};

static struct bootinfo_fbinfo g_fbinfo;

static struct bootinfo g_bootinfo = {
    .memlayout = &g_memlayout,
    .cmdline = g_cmdline,
    .modules = &g_modules,
    .mmap = NULL,
    .fbinfo = NULL,
};

static struct bootinfo_platform g_bootinfo_platform;

static void parse_mb2_cmdline(const struct mb_tag_string *strtag) {
    if (g_cmdline[0] != '\0') {
        kerror("multiboot: duplicated boot cmdline is ignored");
        return;
    }

    const size_t maxsz = strtag->tag.size - offsetof(struct mb_tag_string, string);
    strsncpy(g_cmdline, sizeof(g_cmdline), strtag->string, maxsz);
}

static void parse_mb2_module(const struct mb_tag_module *module) {
    if (g_modules.length >= MAX_MODULE_ENTRIES) {
        kerror("multiboot: too many modules; some modules are ignored");
        return;
    }

    struct bootinfo_module *out = &g_module_entries[g_modules.length++];

    out->start = module->mod_start;
    out->end = module->mod_end;
    out->loaded = false;

    const size_t maxsz = module->tag.size - offsetof(struct mb_tag_module, cmdline);
    strsncpy(out->name, sizeof(out->name), module->cmdline, maxsz);
}

static void parse_mb2_mmap(const struct mb_tag_mmap *mmap) {
    const struct bootinfo_mmap *sanitized = bootinfo_e820_get_sanitized();
    if (sanitized->entries != NULL) {
        kerror("multiboot: duplicated boot mmap is ignored");
        return;
    }

    const char *entry_ptr = (const char *)mmap + sizeof(*mmap);
    const char *entry_end = (const char *)mmap + mmap->tag.size;

    if (mmap->entry_size < sizeof(struct mb_mmap_entry)) {
        kerror("multiboot: boot mmap entry_size too small");
        return;
    }

    while (entry_ptr + mmap->entry_size <= entry_end) {
        const struct mb_mmap_entry *entry = (const struct mb_mmap_entry *)entry_ptr;

        if (!bootinfo_e820_push(entry)) {
            kerror("multiboot: too many boot mmap entries, some entries are ignored");
            break;
        }

        entry_ptr += mmap->entry_size;
    }

    bootinfo_e820_sanitize();
}

static bool is_supported_rgb(const struct mb_tag_framebuffer_direct *fb) {
    if (fb->fb.framebuffer_bpp != 32) {
        return false;
    } else if (fb->framebuffer_red_field_position != 16) {
        return false;
    } else if (fb->framebuffer_red_mask_size != 8) {
        return false;
    } else if (fb->framebuffer_green_field_position != 8) {
        return false;
    } else if (fb->framebuffer_green_mask_size != 8) {
        return false;
    } else if (fb->framebuffer_blue_field_position != 0) {
        return false;
    } else if (fb->framebuffer_blue_mask_size != 8) {
        return false;
    }
    return true;
}

static void parse_mb2_fb(const struct mb_tag_framebuffer *fb) {
    if (g_fbinfo.addr != 0) {
        kerror("multiboot: duplicated boot fbinfo is ignored");
        return;
    }

    if (fb->framebuffer_type != MULTIBOOT_FRAMEBUFFER_TYPE_RGB) {
        kwarn("multiboot: unsupported framebuffer (type=%d)", fb->framebuffer_type);
        return;
    }

    const struct mb_tag_framebuffer_direct *direct = (const struct mb_tag_framebuffer_direct *)fb;
    if (!is_supported_rgb(direct)) {
        kwarn("multiboot: unsupported framebuffer (bpp=%d, pos=%d:%d:%d, mask=%02x/%02x/%02x)",
            direct->fb.framebuffer_bpp, direct->framebuffer_red_field_position,
            direct->framebuffer_green_field_position, direct->framebuffer_blue_field_position,
            direct->framebuffer_red_mask_size, direct->framebuffer_green_mask_size,
            direct->framebuffer_blue_mask_size);
        return;
    }

    g_fbinfo.addr = fb->framebuffer_addr;
    g_fbinfo.pitch = fb->framebuffer_pitch;
    g_fbinfo.width = fb->framebuffer_width;
    g_fbinfo.height = fb->framebuffer_height;
    g_fbinfo.bpp = fb->framebuffer_bpp;

    g_bootinfo.fbinfo = &g_fbinfo;
}

static void parse_mb2_rsdp(const struct mb_tag_old_acpi *rsdp) {
    if (g_bootinfo_platform.is_rsdp_present) {
        kerror("multiboot: duplicated rsdp is ignored");
    }

    if (rsdp->tag.size != sizeof(*rsdp) + sizeof(struct bootinfo_rsdp)) {
        kerror("multiboot: invalid rsdp information");
    }
    memcpy(&g_bootinfo_platform.rsdp, rsdp->rsdp, sizeof(struct bootinfo_rsdp));
    g_bootinfo_platform.is_rsdp_present = true;
}

static void parse_mb2_xsdp(const struct mb_tag_new_acpi *xsdp) {
    if (g_bootinfo_platform.is_xsdp_present) {
        kerror("multiboot: duplicated rsdp is ignored");
    }

    if (xsdp->tag.size != sizeof(*xsdp) + sizeof(struct bootinfo_xsdp)) {
        kerror("multiboot: invalid rsdp information");
    }
    memcpy(&g_bootinfo_platform.xsdp, xsdp->rsdp, sizeof(struct bootinfo_xsdp));
    g_bootinfo_platform.is_xsdp_present = true;
}

static void parse_mb2_info(uint32_t mb2_info_pa) {
    const uint8_t *base = (const uint8_t *)(uintptr_t)mb2_info_pa;

    const uint32_t total_size = *(const uint32_t *)base;
    if (total_size < 8) {
        kerror("multiboot: invalid total_size");
        return;
    }

    for (uint32_t off = 8; off + 8 <= total_size;) {
        const struct mb_tag *tag = (const struct mb_tag *)(base + off);
        if (tag->size < sizeof(*tag)) {
            kerror("multiboot: invalid tag size");
            return;
        }

        if (tag->type == MULTIBOOT_TAG_TYPE_END) {
            break;
        }

        const uint32_t next_off = align_ceil_u32_p2(off + tag->size, MULTIBOOT_TAG_ALIGN);
        if (next_off <= off || next_off > total_size) {
            kerror("multiboot: invalid tag bounds");
            return;
        }

#define CASE_TYPE(value, type, func) \
            case (value): \
                if (tag->size < sizeof(type)) { \
                    kerror("multiboot: invalid tag size"); \
                } else { \
                    (func)((const type *)tag); \
                } \
                break;

        switch (tag->type) {
            CASE_TYPE(MULTIBOOT_TAG_TYPE_CMDLINE, struct mb_tag_string, parse_mb2_cmdline)
            CASE_TYPE(MULTIBOOT_TAG_TYPE_MODULE, struct mb_tag_module, parse_mb2_module)
            CASE_TYPE(MULTIBOOT_TAG_TYPE_MMAP, struct mb_tag_mmap, parse_mb2_mmap)
            CASE_TYPE(MULTIBOOT_TAG_TYPE_FRAMEBUFFER, struct mb_tag_framebuffer, parse_mb2_fb)
            CASE_TYPE(MULTIBOOT_TAG_TYPE_ACPI_OLD, struct mb_tag_old_acpi, parse_mb2_rsdp)
            CASE_TYPE(MULTIBOOT_TAG_TYPE_ACPI_NEW, struct mb_tag_new_acpi, parse_mb2_xsdp)
        }

#undef CASE_TYPE

        off = next_off;
    }
}

void bootinfo_init(void) {
    if (g_boot_mb2_info.magic != MULTIBOOT2_BOOTLOADER_MAGIC) {
        panic("kernel is not booted by multiboot2-compliant bootloader");
    }

    parse_mb2_info(g_boot_mb2_info.addr);

    g_bootinfo.mmap = bootinfo_e820_get_sanitized();
}

static void kerror_module(struct bootinfo_module *module) {
    kerror("multiboot: boot module is not properly placed. ([%#" PRIphys "x, %#" PRIphys "x) '%s')",
        module->start, module->end, module->name);
}

void bootinfo_reserve_memory(struct mmap_mut *mut) {
    for (uint32_t i = 0; i < g_modules.length; i++) {
        struct bootinfo_module *const module = &g_module_entries[i];

        if (module->start == module->end) {
            continue;
        }

        struct memrange range;
        if (!memrange_containing_page(module->start, module->end, &range)) {
            kerror_module(module);
            continue;
        }
        if (!mmap_add_entry(mut, range, MMAP_ENTRY_RESERVED)) {
            kerror_module(module);
            continue;
        }

        module->loaded = true;
    }
}

const struct bootinfo *bootinfo_get(void) {
    return &g_bootinfo;
}

const struct bootinfo_platform *bootinfo_platform_get(void) {
    return &g_bootinfo_platform;
}

const char *bootinfo_mmap_entry_type_str(bootinfo_mmap_entry_type_t type) {
    static_assert((int)PLATFORM_MMAP_ENTRY_USABLE == (int)MMAP_ENTRY_USABLE);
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
