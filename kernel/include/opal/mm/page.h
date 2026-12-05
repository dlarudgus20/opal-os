#ifndef OPAL_MM_PAGE_H
#define OPAL_MM_PAGE_H

#include <opal/mm/types.h>
#include <opal/utils/linkedlist.h>

#define PFN_VALID_BITWIDTH (PHYS_BITWIDTH - PAGE_BITWIDTH)

typedef uint16_t page_flags_t;

enum : page_flags_t {
    PAGE_FLAG_RESERVED = 1u << 0,

    PAGE_FLAG_BUDDY_FREE = 1u << 1,
    PAGE_FLAG_BUDDY_HEAD = 1u << 2,
};

struct mmap_mut;

struct page {
    page_flags_t flags;
    uint16_t refcount;
    uint8_t buddy_order;
    struct linkedlist_link buddy_link;
};

void mm_pages_init(struct mmap_mut *mut);

[[nodiscard]] pfn_t pfn_get_end(void);
[[nodiscard]] bool pfn_is_valid(pfn_t pfn);

[[nodiscard]] phys_addr_t pfn_to_phys(pfn_t pfn);
[[nodiscard]] pfn_t phys_to_pfn(phys_addr_t pa);

[[nodiscard]] struct page *pfn_to_page(pfn_t pfn);
[[nodiscard]] pfn_t page_to_pfn(struct page *page);

[[nodiscard]] void *pfn_to_direct_ptr(pfn_t pfn);
[[nodiscard]] pfn_t direct_ptr_to_pfn(void *ptr);

[[nodiscard]] void *phys_to_direct_ptr(phys_addr_t pa);
[[nodiscard]] phys_addr_t direct_ptr_to_phys(void *ptr);

void mm_pages_print_all(void);

#endif
