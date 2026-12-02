#ifndef OPAL_MM_TYPES_H
#define OPAL_MM_TYPES_H

#include <kc/span.h>

#include <opal/platform/mm/types.h>

#define PRIpfn PRIvirt
#define PFN_INVALID VIRT_ADDR_MAX

typedef virt_addr_t pfn_t;

typedef uint32_t mmap_entry_type_t;

[[nodiscard]] const char *mmap_entry_type_str(mmap_entry_type_t type);

#endif
