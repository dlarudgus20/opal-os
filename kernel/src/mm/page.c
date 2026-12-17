#include <kc/kassert.h>

#include <opal/mm/mmap.h>
#include <opal/mm/page.h>

#include <opal/platform/mm/ptbl.h>
#include <opal/platform/mm/layout.h>

#define PFN_MAX (1ul << PFN_VALID_BITWIDTH)

struct pfn_range {
    pfn_t start;
    pfn_t end;
};

static pfn_t g_pfn_end;

static bool calc_pfn_range(struct memrange range, struct pfn_range *out) {
    const phys_addr_t direct_end_pa = DIRECT_MAP_END_VIRT - DIRECT_MAP_START_VIRT;

    phys_addr_t end = range.end;
    if (end == 0 || end > direct_end_pa) {
        end = direct_end_pa;
    }

    if (range.start >= end) {
        return false;
    }

    out->start = range.start / PAGE_SIZE;
    out->end = end / PAGE_SIZE;
    return true;
}

static virt_addr_t allocate_pages(
    struct mmap_mut *mut, virt_addr_t va, virt_size_t pages_needed, virt_addr_t allocated_end) {
    size_t pages_allocated;

    if (allocated_end > va) {
        pages_allocated = (allocated_end - va) / PAGE_SIZE;
        if (pages_needed <= pages_allocated) {
            return allocated_end;
        }

        va += pages_allocated * PAGE_SIZE;
        pages_needed -= pages_allocated;
    }

    while (pages_needed > 0) {
        phys_addr_t pa;
        pages_allocated = mmap_tmpalloc_pages(mut, pages_needed, &pa);
        if (pages_allocated == 0) {
            panic("mm: out of memory during page initialization");
        }

        const phys_addr_t pa_end = pa + pages_allocated * PAGE_SIZE;
        const virt_addr_t result =
            ptbl_map(mm_kptbl_get(), va, pa, pa_end, PTBL_KERNEL | PTBL_WRITABLE);
        kassert(result != 0, "mm: cannot initialize page");

        va += pages_allocated * PAGE_SIZE;
        pages_needed -= pages_allocated;
    }

    return va;
}

static void initialize_pages(struct pfn_range pfn, mmap_entry_type_t memtype) {
    const page_flags_t flags = memtype == MMAP_ENTRY_USABLE ? 0 : PAGE_FLAG_RESERVED;

    struct page *const base = (struct page *)PAGES_START_VIRT;
    for (pfn_t i = pfn.start; i < pfn.end; i++) {
        base[i] = (struct page){
            .flags = flags,
            .refcount = 0,
            .buddy_order = 0,
            .buddy_link = { .prev = NULL, .next = NULL },
        };
    }
}

void mm_pages_init(struct mmap_mut *mut) {
    const struct mmap *const mmap = mmap_get();

    // allocate with mmap
    virt_addr_t allocated_end = PAGES_START_VIRT;
    for (uint32_t i = 0; i < mmap->length; i++) {
        const struct mmap_entry entry = mmap->entries[i];

        struct pfn_range pfn;
        if (!calc_pfn_range(entry.range, &pfn)) {
            break;
        }

        const virt_addr_t bytes_start = pfn.start * sizeof(struct page);
        const virt_addr_t bytes_end = pfn.end * sizeof(struct page);

        const virt_addr_t page_start = bytes_start / PAGE_SIZE;
        const virt_addr_t page_end = (bytes_end + PAGE_SIZE - 1) / PAGE_SIZE;

        const virt_addr_t va = PAGES_START_VIRT + page_start * PAGE_SIZE;
        allocated_end = allocate_pages(mut, va, page_end - page_start, allocated_end);
    }

    // initialize with modified mmap_mut
    pfn_t last_pfn_end = 0;
    for (uint32_t i = 0; i < mut->length; i++) {
        const struct mmap_entry entry = mut->entries[i];

        struct pfn_range pfn;
        if (!calc_pfn_range(entry.range, &pfn)) {
            break;
        }

        if (pfn.end > last_pfn_end) {
            last_pfn_end = pfn.end;
        }
        initialize_pages(pfn, entry.type);
    }

    g_pfn_end = last_pfn_end;
}

pfn_t pfn_get_end(void) {
    return g_pfn_end;
}

bool pfn_is_valid(pfn_t pfn) {
    const struct mmap *const mmap = mmap_get();

    for (uint32_t i = 0; i < mmap->length; i++) {
        const struct mmap_entry entry = mmap->entries[i];

        struct pfn_range pfn_range;
        if (!calc_pfn_range(entry.range, &pfn_range)) {
            break;
        }

        if (pfn < pfn_range.start) {
            return false;
        } else if (pfn < pfn_range.end) {
            return true;
        }
    }

    return false;
}

phys_addr_t pfn_to_phys(pfn_t pfn) {
    return pfn * PAGE_SIZE;
}

pfn_t phys_to_pfn(phys_addr_t pa) {
    return pa / PAGE_SIZE;
}

struct page *pfn_to_page(pfn_t pfn) {
    kassert(pfn < g_pfn_end);
    return (struct page *)PAGES_START_VIRT + pfn;
}

pfn_t page_to_pfn(struct page *page) {
    virt_addr_t va = (virt_addr_t)page;
    kassert(va >= PAGES_START_VIRT);
    pfn_t pfn = (va - PAGES_START_VIRT) / sizeof(struct page);
    kassert(pfn < g_pfn_end);
    return pfn;
}

void *pfn_to_direct_ptr(pfn_t pfn) {
    kassert(pfn < g_pfn_end);
    return (void *)(DIRECT_MAP_START_VIRT + pfn * PAGE_SIZE);
}

pfn_t direct_ptr_to_pfn(void *ptr) {
    virt_addr_t va = (virt_addr_t)ptr;
    kassert(DIRECT_MAP_START_VIRT <= va && va < DIRECT_MAP_END_VIRT);
    return (va - DIRECT_MAP_START_VIRT) / PAGE_SIZE;
}

void *phys_to_direct_ptr(phys_addr_t pa) {
    kassert(pa <= DIRECT_MAP_END_VIRT - DIRECT_MAP_START_VIRT);
    return (void *)(DIRECT_MAP_START_VIRT + pa);
}

phys_addr_t direct_ptr_to_phys(void *ptr) {
    virt_addr_t va = (virt_addr_t)ptr;
    kassert(DIRECT_MAP_START_VIRT <= va && va <= DIRECT_MAP_END_VIRT);
    return va - DIRECT_MAP_START_VIRT;
}

////

#include <opal/klog.h>

static void print_pfns(pfn_t pfn_start, pfn_t pfn_end, uint16_t flags) {
    ktrivia("PFN [0x%013" PRIpfn ", 0x%013" PRIpfn ")%s\n", pfn_start, pfn_end,
        flags & PAGE_FLAG_RESERVED ? " (reserved)" : "");
}

void mm_pages_print_all(void) {
    const struct mmap *const mmap = mmap_get();

    struct page *prev = NULL;
    pfn_t run_start = 0;
    pfn_t prev_pfn = 0;

    for (uint32_t i = 0; i < mmap->length; i++) {
        const struct mmap_entry entry = mmap->entries[i];

        struct pfn_range pfn_range;
        if (!calc_pfn_range(entry.range, &pfn_range)) {
            break;
        }

        for (pfn_t pfn = pfn_range.start; pfn < pfn_range.end; pfn++) {
            struct page *page = pfn_to_page(pfn);
            if (!prev) {
                prev = page;
                run_start = pfn;
                prev_pfn = pfn;
                continue;
            }

            const bool gap = (pfn != prev_pfn + 1);
            const bool flag_changed = ((prev->flags ^ page->flags) & PAGE_FLAG_RESERVED) != 0;

            if (gap || flag_changed) {
                print_pfns(run_start, prev_pfn + 1, prev->flags);
                prev = page;
                run_start = pfn;
            }

            prev_pfn = pfn;
        }
    }

    if (prev) {
        print_pfns(run_start, prev_pfn + 1, prev->flags);
    }
}
