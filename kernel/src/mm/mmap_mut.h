#ifndef MM_MMAP_MUT_H
#define MM_MMAP_MUT_H

struct mmap_mut;

[[nodiscard]] struct mmap_mut *mmap_create_mut(void);
void mmap_finalize_mut(void);

#endif
