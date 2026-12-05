#ifndef OPAL_MM_MM_H
#define OPAL_MM_MM_H

#include <opal/mm/types.h>

struct buddy_info {
    uint8_t max_order;
    size_t free_pages;
    size_t reserved_pages;
    size_t total_pages;
};

void mm_init(void);

[[nodiscard]] pfn_t mm_alloc_page(uint8_t order);
void mm_free_page(pfn_t pfn, uint8_t order);

[[nodiscard]] void *mm_alloc_page_ptr(uint8_t order);
void mm_free_page_ptr(void *direct_ptr, uint8_t order);

[[nodiscard]] struct buddy_info mm_get_buddy_info(void);

#endif
