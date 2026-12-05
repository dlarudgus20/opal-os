#include <stddef.h>
#include <stdint.h>

#include <kc/kassert.h>
#include <kc/stdlib.h>
#include <kc/string.h>

#include <opal/klog.h>
#include <opal/mm/mm.h>
#include <opal/mm/page.h>
#include <opal/mm/mmap.h>

#include <opal/platform/asm.h>
#include <opal/platform/mm/ptbl.h>
#include <opal/platform/mm/layout.h>

#define HUGE_PAGE_SIZE 0x200000

struct mapctx {
    struct mmap_mut *mut;
    bool is_direct_ready;
};

static struct ptbl *g_kptbl;

static virt_addr_t phys_to_virt_kernel(phys_addr_t pa) {
    return pa - KERNEL_START_PHYS + KERNEL_START_VIRT;
}

static virt_addr_t phys_to_virt_direct(phys_addr_t pa) {
    return DIRECT_MAP_START_VIRT + pa;
}

__attribute__((used)) static phys_addr_t virt_to_phys_direct(virt_addr_t va) {
    return va - DIRECT_MAP_START_VIRT;
}

static virt_addr_t phys_to_virt_table(const struct mapctx *ctx, phys_addr_t pa) {
    if (!ctx->is_direct_ready) {
        kassert(pa < EARLYMAP_END_PHYS, "early pagetable overflow");
        return phys_to_virt_kernel(pa);
    } else {
        return phys_to_virt_direct(pa);
    }
}

static phys_addr_t allocate_page(const struct mapctx *ctx) {
    phys_addr_t addr;
    if (!mmap_tmpalloc_page(ctx->mut, &addr)) {
        addr = 0;
    }
    return addr;
}

static bool expand_hugepage(const struct mapctx *ctx, pte_t *pde) {
    const phys_addr_t pt_pa = allocate_page(ctx);
    if (pt_pa == 0) {
        return false;
    }

    struct ptbl *const pt = (struct ptbl *)phys_to_virt_table(ctx, pt_pa);
    const pte_t flags = (*pde & ~PTE_MASK_ADDR) & ~PTE_FLAG_HUGE;

    phys_addr_t pa = *pde & PTE_MASK_ADDR;
    for (unsigned i = 0; i < PAGETABLE_LENGTH; i++) {
        pt->entries[i] = pa | flags;
        pa += PAGE_SIZE;
    }

    *pde = pt_pa | flags;
    return true;
}

static struct ptbl *get_or_alloc_table(
    const struct mapctx *ctx, struct ptbl *parent, size_t index, pte_t flags, bool allow_huge) {
    pte_t *const entry = &parent->entries[index];

    if (*entry & PTE_FLAG_PRESENT) {
        if (*entry & PTE_FLAG_HUGE) {
            kassert(allow_huge, "unexpected huge page");
            if (!expand_hugepage(ctx, entry)) {
                return NULL;
            }
        }
        return (struct ptbl *)phys_to_virt_table(ctx, *entry & PTE_MASK_ADDR);
    }

    const phys_addr_t child_pa = allocate_page(ctx);
    if (child_pa == 0) {
        return NULL;
    }
    struct ptbl *child = (struct ptbl *)phys_to_virt_table(ctx, child_pa);

    memset(child, 0, sizeof(*child));
    parent->entries[index] = child_pa | PTE_FLAG_PRESENT | PTE_FLAG_WRITABLE | flags;
    return child;
}

static bool map_4k(
    const struct mapctx *ctx, struct ptbl *ptbl, virt_addr_t va, phys_addr_t pa, pte_t flags) {
    const size_t i4 = (va >> 39) & 0x1ffu;
    const size_t i3 = (va >> 30) & 0x1ffu;
    const size_t i2 = (va >> 21) & 0x1ffu;
    const size_t i1 = (va >> 12) & 0x1ffu;

    struct ptbl *const pdpt = get_or_alloc_table(ctx, ptbl, i4, flags, false);
    if (!pdpt) {
        return false;
    }
    struct ptbl *const pd = get_or_alloc_table(ctx, pdpt, i3, flags, false);
    if (!pd) {
        return false;
    }
    struct ptbl *const pt = get_or_alloc_table(ctx, pd, i2, flags, true);
    if (!pt) {
        return false;
    }

    pte_t *const pte = &pt->entries[i1];
    if (*pte & PTE_FLAG_PRESENT) {
        return false;
    }

    *pte = (pa & PTE_MASK_ADDR) | flags;
    return true;
}

static bool map_2m(
    const struct mapctx *ctx, struct ptbl *ptbl, virt_addr_t va, phys_addr_t pa, pte_t flags) {
    const size_t i4 = (va >> 39) & 0x1ffu;
    const size_t i3 = (va >> 30) & 0x1ffu;
    const size_t i2 = (va >> 21) & 0x1ffu;

    struct ptbl *const pdpt = get_or_alloc_table(ctx, ptbl, i4, flags, false);
    if (!pdpt) {
        return false;
    }
    struct ptbl *const pd = get_or_alloc_table(ctx, pdpt, i3, flags, false);
    if (!pd) {
        return false;
    }

    pte_t *const pde = &pd->entries[i2];
    if (*pde & PTE_FLAG_PRESENT) {
        return false;
    }

    *pde = (pa & PTE_MASK_ADDR) | flags | PTE_FLAG_HUGE;
    return true;
}

static virt_addr_t map_range(const struct mapctx *ctx, struct ptbl *ptbl, virt_addr_t va,
    phys_addr_t pa_begin, phys_addr_t pa_end, pte_t flags) {
    kassert(pa_end > pa_begin);
    kassert(va % PAGE_SIZE == 0);

    if (va == 0) {
        return 0;
    }

    virt_addr_t va_cur = va;
    phys_addr_t pa_cur = pa_begin;
    phys_addr_t len = pa_end - pa_begin;
    kassert(len % PAGE_SIZE == 0);

    while (len > 0) {
        bool can_use_huge = (len >= HUGE_PAGE_SIZE) && ((va_cur & (HUGE_PAGE_SIZE - 1)) == 0)
            && ((pa_cur & (HUGE_PAGE_SIZE - 1)) == 0);

        if (can_use_huge) {
            if (!map_2m(ctx, ptbl, va_cur, pa_cur, flags)) {
                goto err;
            }
            va_cur += HUGE_PAGE_SIZE;
            pa_cur += HUGE_PAGE_SIZE;
            len -= HUGE_PAGE_SIZE;
        } else {
            if (!map_4k(ctx, ptbl, va_cur, pa_cur, flags)) {
                goto err;
            }
            va_cur += PAGE_SIZE;
            pa_cur += PAGE_SIZE;
            len -= PAGE_SIZE;
        }
    }

    return va_cur;

err:
    //pagetable_unmap(ptbl, va, pa_cur - pa, false);
    //return 0;
    panic("map_range()");
}

static void do_direct_map(struct mapctx *ctx, struct ptbl *ptbl) {
    const struct mmap *const mmap = mmap_get();
    for (size_t i = 0; i < mmap->length; i++) {
        const struct mmap_entry *const entry = &mmap->entries[i];

        phys_addr_t pa_begin = entry->range.begin;
        phys_size_t pa_end = entry->range.end;

        if (pa_end != 0 && pa_end <= EARLYMAP_END_PHYS) {
            continue;
        }

        if (pa_begin < EARLYMAP_END_PHYS) {
            pa_begin = EARLYMAP_END_PHYS;
        }

        const virt_addr_t va_begin = DIRECT_MAP_START_VIRT + pa_begin;
        const virt_addr_t va_end = va_begin + (pa_end - pa_begin);

        if (va_begin < DIRECT_MAP_START_VIRT || va_begin >= DIRECT_MAP_END_VIRT) {
            kerror("mm: too much lowmem: [%#" PRIphys "x, %#" PRIphys "x)", pa_begin, pa_end);
            break;
        }

        if (va_end < va_begin || va_end > DIRECT_MAP_END_VIRT) {
            // the maximum physical address of the endpoint of direct map
            pa_end = DIRECT_MAP_END_VIRT - DIRECT_MAP_START_VIRT;
        }

        map_range(ctx, ptbl, va_begin, pa_begin, pa_end, PTE_FLAG_PRESENT | PTE_FLAG_WRITABLE);
        mmap_extend_tmpalloc(ctx->mut, pa_end);
    }
}

void mm_kptbl_init(struct mmap_mut *mut) {
    struct mapctx ctx = { .mut = mut, .is_direct_ready = false };

    const phys_addr_t pml4_pa = allocate_page(&ctx);
    if (pml4_pa == 0) {
        panic("mm: cannot initialize page");
    }

    struct ptbl *ptbl = (struct ptbl *)phys_to_virt_kernel(pml4_pa);
    memset(ptbl, 0, sizeof(*ptbl));

    // higher half kernel area pdpts
    for (unsigned i = 0; i < PAGETABLE_LENGTH / 2; i++) {
        const phys_addr_t pdpt_pa = allocate_page(&ctx);
        if (pdpt_pa == 0) {
            panic("mm: cannot initialize page");
        }

        struct ptbl *const pdpt = (struct ptbl *)phys_to_virt_kernel(pdpt_pa);
        memset(pdpt, 0, sizeof(*pdpt));
        ptbl->entries[PAGETABLE_LENGTH / 2 + i] = pdpt_pa | PTE_FLAG_PRESENT | PTE_FLAG_WRITABLE;
    }

    // kernel image
    virt_addr_t va = KERNEL_START_VIRT;
    va = map_range(&ctx, ptbl, va, (phys_addr_t)__kernel_start_lma, (phys_addr_t)__rodata_end_lma,
        PTE_FLAG_PRESENT);
    va = map_range(&ctx, ptbl, va, (phys_addr_t)__rodata_end_lma, (phys_addr_t)__before_stack_lba,
        PTE_FLAG_PRESENT | PTE_FLAG_WRITABLE);
    map_range(&ctx, ptbl, KSTACK_START_VIRT, (phys_addr_t)__stack_bottom_lma,
        (phys_addr_t)__kernel_end_lma, PTE_FLAG_PRESENT | PTE_FLAG_WRITABLE);

    // direct map (early)
    map_range(&ctx, ptbl, DIRECT_MAP_START_VIRT, 0, EARLYMAP_END_PHYS,
        PTE_FLAG_PRESENT | PTE_FLAG_WRITABLE);

    // update cr3
    // old ptbl points in bootstrap map, which is invalid from now.
    write_cr3(pml4_pa);
    ptbl = (struct ptbl *)phys_to_virt_direct(pml4_pa);
    g_kptbl = ptbl;
    ctx.is_direct_ready = true;

    // remaining direct map
    do_direct_map(&ctx, ptbl);
}

struct ptbl *mm_kptbl_get(void) {
    return g_kptbl;
}

////

static void print_pte_flags(pte_t entry) {
    bool printed = false;
#define FLAG(name) \
    if (entry & PTE_FLAG_##name) { \
        if (!printed) printed = true; \
        else ktrivia(" | "); \
        ktrivia(#name); \
    }
    FLAG(PRESENT)
    FLAG(WRITABLE)
    FLAG(USER)
    FLAG(WRITE_THROUGH)
    FLAG(NO_CACHE)
    FLAG(ACCESSED)
    FLAG(DIRTY)
    FLAG(HUGE)
    FLAG(GLOBAL)
    FLAG(NO_EXECUTE)
#undef FLAG
    if (!printed) {
        ktrivia("0");
    }
}

static pte_t get_leaf_flags(pte_t entry) {
    return (entry & ~PTE_MASK_ADDR) & ~(PTE_FLAG_ACCESSED | PTE_FLAG_DIRTY);
}

static void print_pagetable_recur(
    struct ptbl *table, const char *names[], unsigned depth, uintptr_t pagesize, uintptr_t va) {
    int leaf_begin = -1;
    for (int idx = 0; idx <= PAGETABLE_LENGTH; idx++) {
        bool present = idx < PAGETABLE_LENGTH && (table->entries[idx] & PTE_FLAG_PRESENT);
        bool leaf = present && (depth == 3 || (table->entries[idx] & PTE_FLAG_HUGE));

        if (leaf_begin != -1) {
            const pte_t prev = table->entries[idx - 1];
            const pte_t prev_flags = get_leaf_flags(prev);
            const phys_addr_t prev_addr = prev & PTE_MASK_ADDR;

            bool skip = leaf;
            if (leaf) {
                skip &= prev_addr + pagesize == (table->entries[idx] & PTE_MASK_ADDR);
                skip &= prev_flags == get_leaf_flags(table->entries[idx]);
            }

            if (!skip) {
                unsigned shifts[] = { 39, 30, 21, 12 };

                phys_addr_t pa = table->entries[leaf_begin] & PTE_MASK_ADDR;
                phys_size_t len = (phys_size_t)(idx - leaf_begin) * pagesize;
                virt_addr_t sign = 0xffff800000000000;
                virt_addr_t v_raw = (va << 9 | (virt_addr_t)leaf_begin) << shifts[depth];
                virt_addr_t v_ext = v_raw & sign ? v_raw | sign : v_raw;

                ktrivia("%s %#018" PRIvirt "-%#018" PRIvirt " to %#" PRIphys "-%#" PRIphys ": ",
                    names[depth], v_ext, v_ext + len, pa, pa + len);
                print_pte_flags(prev_flags);
                ktrivia("\n");
                leaf_begin = leaf ? idx : -1;
            }
        }
        if (leaf) {
            if (leaf_begin == -1) {
                leaf_begin = idx;
            }
            continue;
        }
        if (!present) {
            continue;
        }

        pte_t entry = table->entries[idx];
        phys_addr_t pa = entry & PTE_MASK_ADDR;

        ktrivia("%s %#7x to %#" PRIphys ": ", names[depth], idx, pa);
        print_pte_flags(entry);
        ktrivia("\n");

        struct ptbl *subtable = (struct ptbl *)phys_to_virt_direct(pa);
        print_pagetable_recur(subtable, names, depth + 1, pagesize >> 9, va << 9 | idx);
    }
}

void mm_kptbl_print(void) {
    const char *names[] = { "PML4E", " PDPE", "  PDE", "   PT" };
    print_pagetable_recur(g_kptbl, names, 0, (uintptr_t)1 << 39, 0);
}
