#include <opal/mm/mm.h>
#include <opal/mm/mmap.h>
#include <opal/mm/tmpalloc.h>

#include <opal/klog.h>

#include "mmap_mut.h"

void mm_init(void) {
    struct mmap_mut mut;
    struct tmpalloc ta;

    mmap_create_mut(&mut, &ta);

    phys_addr_t addr;
    if (!tmpalloc_alloc_page(&ta, &addr)) {
        kerror("tmpalloc_alloc_page failed");
    } else {
        kinfo("tmpalloc: %#lx", addr);
    }

    mmap_finalize_mut(&mut);
}
