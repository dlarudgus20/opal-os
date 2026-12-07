#ifndef MM_MMAP_MUT_H
#define MM_MMAP_MUT_H

struct mmap_mut;

void mmap_create_mut(struct mmap_mut *mut);
void mmap_finalize_mut(struct mmap_mut *mut);

#endif
