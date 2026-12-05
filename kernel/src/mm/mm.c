#include <opal/mm/mm.h>
#include <opal/mm/mmap.h>

#include <opal/platform/mm/ptbl.h>

#include "mmap_mut.h"

void mm_init(void) {
    struct mmap_mut *mut = mmap_create_mut();

    mm_kptbl_init(mut);

    mmap_finalize_mut();
}
