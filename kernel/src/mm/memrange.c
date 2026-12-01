#include <stdckdint.h>

#include <kc/stdlib.h>

#include <opal/mm/memrange.h>

bool memrange_covered_page(phys_addr_t begin, phys_addr_t end, struct memrange *out) {
    const phys_addr_t page_mask = PAGE_SIZE - 1;
    phys_addr_t page_begin;
    if (ckd_add(&page_begin, begin, page_mask)) {
        return false;
    }
    page_begin &= ~page_mask;
    const phys_addr_t page_end = end & ~page_mask;
    if (end != 0 && page_begin >= page_end) {
        return false;
    }
    *out = (struct memrange){ .begin = page_begin, .end = page_end };
    return true;
}

bool memrange_containing_page(phys_addr_t begin, phys_addr_t end, struct memrange *out) {
    if (end != 0 && begin >= end) {
        return false;
    }
    const phys_addr_t page_mask = PAGE_SIZE - 1;
    const phys_addr_t page_begin = begin & ~page_mask;
    // Rounding past PHYS_ADDR_MAX produces the end-of-address-space sentinel.
    const phys_addr_t page_end = (end + page_mask) & ~page_mask;
    *out = (struct memrange){ .begin = page_begin, .end = page_end };
    return true;
}

bool memrange_end(struct memrange range, phys_addr_t *end) {
    *end = range.end;
    return range.end != 0;
}

bool memrange_is_addr_right(struct memrange range, phys_addr_t addr) {
    return range.end != 0 && range.end <= addr;
}

bool memrange_replace_begin(struct memrange *range, phys_addr_t begin) {
    if (range->end != 0 && range->end <= begin) {
        return false;
    }
    range->begin = begin;
    return true;
}

bool memrange_is_overlapping(struct memrange a, struct memrange b) {
    return !memrange_is_addr_right(a, b.begin) && !memrange_is_addr_right(b, a.begin);
}

bool memrange_intersection(struct memrange a, struct memrange b, struct memrange *out) {
    if (!memrange_is_overlapping(a, b)) {
        return false;
    }

    phys_addr_t begin = MAX(a.begin, b.begin);
    phys_addr_t end = a.end;
    if (end == 0 || (b.end != 0 && b.end < a.end)) {
        end = b.end;
    }
    *out = (struct memrange){ .begin = begin, .end = end };
    return true;
}
