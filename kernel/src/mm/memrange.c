#include <stdckdint.h>

#include <kc/stdlib.h>

#include <opal/mm/memrange.h>

bool memrange_covered_page(phys_addr_t start, phys_addr_t end, struct memrange *out) {
    const phys_addr_t page_mask = PAGE_SIZE - 1;
    phys_addr_t page_start;
    if (ckd_add(&page_start, start, page_mask)) {
        return false;
    }
    page_start &= ~page_mask;
    const phys_addr_t page_end = end & ~page_mask;
    if (end != 0 && page_start >= page_end) {
        return false;
    }
    *out = (struct memrange){ .start = page_start, .end = page_end };
    return true;
}

bool memrange_containing_page(phys_addr_t start, phys_addr_t end, struct memrange *out) {
    if (end != 0 && start >= end) {
        return false;
    }
    const phys_addr_t page_mask = PAGE_SIZE - 1;
    const phys_addr_t page_start = start & ~page_mask;
    // Rounding past PHYS_ADDR_MAX produces the end-of-address-space sentinel.
    const phys_addr_t page_end = (end + page_mask) & ~page_mask;
    *out = (struct memrange){ .start = page_start, .end = page_end };
    return true;
}

bool memrange_end(struct memrange range, phys_addr_t *end) {
    *end = range.end;
    return range.end != 0;
}

bool memrange_is_addr_right(struct memrange range, phys_addr_t addr) {
    return range.end != 0 && range.end <= addr;
}

bool memrange_is_overlapping(struct memrange a, struct memrange b) {
    return !memrange_is_addr_right(a, b.start) && !memrange_is_addr_right(b, a.start);
}

bool memrange_intersection(struct memrange a, struct memrange b, struct memrange *out) {
    if (!memrange_is_overlapping(a, b)) {
        return false;
    }

    phys_addr_t start = MAX(a.start, b.start);
    phys_addr_t end = a.end;
    if (end == 0 || (b.end != 0 && b.end < a.end)) {
        end = b.end;
    }
    *out = (struct memrange){ .start = start, .end = end };
    return true;
}
