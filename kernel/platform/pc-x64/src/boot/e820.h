#ifndef PLATFORM_BOOT_E280_H
#define PLATFORM_BOOT_E280_H

#include <opal/platform/boot/bootinfo.h>

#include "multiboot2.h"

bool bootinfo_e820_push(const struct mb_mmap_entry *entry);
void bootinfo_e820_sanitize(void);

const struct bootinfo_mmap *bootinfo_e820_get_sanitized(void);

#endif
