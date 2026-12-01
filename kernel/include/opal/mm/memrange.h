#ifndef OPAL_MM_MEMRANGE_H
#define OPAL_MM_MEMRANGE_H

#include <opal/mm/types.h>

// non-empty, page-aligned memory range.
// if end == 0, range is [begin, PHYS_SIZE_MAX].
// otherwise, begin < end.
struct memrange {
    phys_addr_t begin;
    phys_addr_t end;
};

// end == 0 denotes the end of the address space. On failure, out is unchanged.
// covered_page fails when no full page is contained in the input range.
bool memrange_covered_page(phys_addr_t begin, phys_addr_t end, struct memrange *out);
// containing_page fails for empty or reversed input ranges with a nonzero end.
bool memrange_containing_page(phys_addr_t begin, phys_addr_t end, struct memrange *out);

bool memrange_end(struct memrange range, phys_addr_t *end);
bool memrange_is_addr_right(struct memrange range, phys_addr_t addr);
bool memrange_replace_begin(struct memrange *range, phys_addr_t begin);
bool memrange_is_overlapping(struct memrange a, struct memrange b);

bool memrange_intersection(struct memrange a, struct memrange b, struct memrange *out);

#endif
