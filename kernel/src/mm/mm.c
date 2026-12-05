#include <opal/mm/mm.h>
#include <opal/mm/mmap.h>
#include <opal/mm/page.h>

#include <opal/platform/mm/ptbl.h>

#include "mmap_mut.h"

void mm_init(void) {
    struct mmap_mut *mut = mmap_create_mut();

    mm_kptbl_init(mut);
    mm_pages_init(mut);

    mm_kptbl_finalize_tmpalloc();
    mmap_finalize_mut();
}
