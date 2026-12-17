#ifndef OPAL_PLATFORM_MM_PTBL_H
#define OPAL_PLATFORM_MM_PTBL_H

#include <opal/mm/types.h>

typedef uint64_t pte_t;

#define PTE_FLAG_PRESENT        (1ul << 0)
#define PTE_FLAG_WRITABLE       (1ul << 1)
#define PTE_FLAG_USER           (1ul << 2)
#define PTE_FLAG_WRITE_THROUGH  (1ul << 3)
#define PTE_FLAG_NO_CACHE       (1ul << 4)
#define PTE_FLAG_ACCESSED       (1ul << 5)
#define PTE_FLAG_DIRTY          (1ul << 6)
#define PTE_FLAG_HUGE           (1ul << 7)
#define PTE_FLAG_GLOBAL         (1ul << 8)
#define PTE_FLAG_NO_EXECUTE     (1ul << 63)
#define PTE_MASK_ADDR           0x000ffffffffff000ul

#define PTBL_KERNEL     PTE_FLAG_PRESENT
#define PTBL_USER       (PTE_FLAG_PRESENT | PTE_FLAG_USER)
#define PTBL_WRITABLE   PTE_FLAG_WRITABLE

#define PAGETABLE_LENGTH 512

struct ptbl {
    alignas(PAGE_SIZE) pte_t entries[PAGETABLE_LENGTH];
};

struct mmap_mut;

void mm_kptbl_init(struct mmap_mut *mut);
void mm_kptbl_finalize_tmpalloc(void);

[[nodiscard]] struct ptbl *mm_kptbl_get(void);

void mm_kptbl_print(void);

virt_addr_t ptbl_map(
    struct ptbl *ptbl, virt_addr_t va, phys_addr_t pa_start, phys_addr_t pa_end, pte_t flags);
virt_addr_t ptbl_unmap(struct ptbl *ptbl, virt_addr_t va_start, virt_addr_t va_end, bool flush_tlb);

#endif
