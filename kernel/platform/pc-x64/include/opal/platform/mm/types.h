#ifndef OPAL_PLATFORM_MM_TYPES_H
#define OPAL_PLATFORM_MM_TYPES_H

#include <kc/inttypes.h>

#define PAGE_BITWIDTH 12
#define PAGE_SIZE (1 << PAGE_BITWIDTH)

#define PHYS_ADDR_MAX UINTPTR_MAX
#define PHYS_SIZE_MAX UINTPTR_MAX
#define PHYS_BITWIDTH UINTPTR_WIDTH

#define VIRT_ADDR_MAX UINTPTR_MAX
#define VIRT_SIZE_MAX UINTPTR_MAX
#define VIRT_BITWIDTH UINTPTR_WIDTH

#define PRIvirt PRIxPTR
#define PRIphys PRIxPTR

typedef uintptr_t phys_addr_t;
typedef uintptr_t phys_size_t;
typedef uintptr_t virt_addr_t;
typedef uintptr_t virt_size_t;

#endif
