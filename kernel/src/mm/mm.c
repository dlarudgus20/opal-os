#include <opal/mm/mm.h>
#include <opal/mm/mmap.h>
#include <opal/mm/page.h>
#include <opal/mm/buddy.h>
#include <opal/mm/kmalloc.h>
#include <opal/mm/vmap.h>

#include <opal/locks/spinlock.h>

#include <opal/platform/mm/ptbl.h>

#include "mmap_mut.h"

static struct buddy g_buddy;
static DEFINE_SPINLOCK(g_buddy_lock);

void mm_init(void) {
    {
        struct mmap_mut mut;
        mmap_create_mut(&mut);

        mm_kptbl_init(&mut);
        mm_pages_init(&mut);

        mm_kptbl_finalize_tmpalloc();
        mmap_finalize_mut(&mut);
    }

    buddy_create(&g_buddy, mmap_get());
    kmalloc_init();

    mm_vmap_init();
}

pfn_t mm_alloc_page(uint8_t order) {
    irqsave_t irqsave = irqspin_acquire(&g_buddy_lock);
    pfn_t pfn = buddy_alloc(&g_buddy, order);
    irqspin_release(&g_buddy_lock, &irqsave);
    return pfn;
}

void mm_free_page(pfn_t pfn, uint8_t order) {
    irqsave_t irqsave = irqspin_acquire(&g_buddy_lock);
    buddy_free(&g_buddy, pfn, order);
    irqspin_release(&g_buddy_lock, &irqsave);
}

void *mm_alloc_page_ptr(uint8_t order) {
    irqsave_t irqsave = irqspin_acquire(&g_buddy_lock);
    pfn_t pfn = buddy_alloc(&g_buddy, order);
    void *direct_ptr = NULL;
    if (pfn != PFN_INVALID) {
        direct_ptr = pfn_to_direct_ptr(pfn);
    }
    irqspin_release(&g_buddy_lock, &irqsave);
    return direct_ptr;
}

void mm_free_page_ptr(void *direct_ptr, uint8_t order) {
    irqsave_t irqsave = irqspin_acquire(&g_buddy_lock);
    pfn_t pfn = direct_ptr_to_pfn(direct_ptr);
    buddy_free(&g_buddy, pfn, order);
    irqspin_release(&g_buddy_lock, &irqsave);
}

struct buddy_info mm_get_buddy_info(void) {
    irqsave_t irqsave = irqspin_acquire(&g_buddy_lock);
    struct buddy_info info = {
        .max_order = g_buddy.max_order,
        .free_pages = g_buddy.free_pages,
        .reserved_pages = g_buddy.reserved_pages,
        .total_pages = g_buddy.total_pages,
    };
    irqspin_release(&g_buddy_lock, &irqsave);
    return info;
}
