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

static struct mmap_mut *g_mmap_mut;
static bool g_is_direct_ready;

static struct ptbl *g_kptbl;

static virt_addr_t phys_to_virt_kernel(phys_addr_t pa) {
    return pa - KERNEL_START_PHYS + KERNEL_START_VIRT;
}

static virt_addr_t phys_to_virt_direct(phys_addr_t pa) {
    return DIRECT_MAP_START_VIRT + pa;
}

static virt_addr_t phys_to_virt_table(phys_addr_t pa) {
    if (!g_is_direct_ready) {
        kassert(pa < EARLYMAP_END_PHYS, "early pagetable overflow");
        return phys_to_virt_kernel(pa);
    } else {
        return phys_to_virt_direct(pa);
    }
}

static phys_addr_t allocate_page(void) {
    if (g_mmap_mut) {
        phys_addr_t addr;
        if (mmap_tmpalloc_pages(g_mmap_mut, 1, &addr) == 0) {
            addr = 0;
        }
        return addr;
    }

    pfn_t pfn = mm_alloc_page(0);
    if (pfn == PFN_INVALID) {
        return 0;
    }
    return pfn_to_phys(pfn);
}

static bool deallocate_page(phys_addr_t pa) {
    kassert(!g_mmap_mut, "cannot deallocate page in tmpalloc phase");

    pfn_t pfn = phys_to_pfn(pa);
    struct page *page = pfn_to_page(pfn);
    if (page->flags & PAGE_FLAG_RESERVED) {
        return false;
    }

    mm_free_page(phys_to_pfn(pa), 0);
    return true;
}

static bool expand_hugepage(pte_t *pde) {
    const phys_addr_t pt_pa = allocate_page();
    if (pt_pa == 0) {
        return false;
    }

    struct ptbl *const pt = (struct ptbl *)phys_to_virt_table(pt_pa);
    const pte_t flags = (*pde & ~PTE_MASK_ADDR) & ~PTE_FLAG_HUGE;

    phys_addr_t pa = *pde & PTE_MASK_ADDR;
    for (unsigned i = 0; i < PAGETABLE_LENGTH; i++) {
        pt->entries[i] = pa | flags;
        pa += PAGE_SIZE;
    }

    *pde = pt_pa | flags;
    return true;
}

static struct ptbl *get_or_alloc_table(struct ptbl *parent, size_t index, pte_t flags) {
    pte_t *const entry = &parent->entries[index];

    if (*entry & PTE_FLAG_PRESENT) {
        if (*entry & PTE_FLAG_HUGE) {
            return NULL;
        }
        return (struct ptbl *)phys_to_virt_table(*entry & PTE_MASK_ADDR);
    }

    const phys_addr_t child_pa = allocate_page();
    if (child_pa == 0) {
        return NULL;
    }
    struct ptbl *child = (struct ptbl *)phys_to_virt_table(child_pa);

    memset(child, 0, sizeof(*child));
    parent->entries[index] = child_pa | PTE_FLAG_PRESENT | PTE_FLAG_WRITABLE | flags;
    return child;
}

static bool map_4k(struct ptbl *ptbl, virt_addr_t va, phys_addr_t pa, pte_t flags) {
    const size_t i4 = (va >> 39) & 0x1ffu;
    const size_t i3 = (va >> 30) & 0x1ffu;
    const size_t i2 = (va >> 21) & 0x1ffu;
    const size_t i1 = (va >> 12) & 0x1ffu;

    struct ptbl *const pdpt = get_or_alloc_table(ptbl, i4, flags);
    if (!pdpt) {
        return false;
    }
    struct ptbl *const pd = get_or_alloc_table(pdpt, i3, flags);
    if (!pd) {
        return false;
    }
    struct ptbl *const pt = get_or_alloc_table(pd, i2, flags);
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

static bool map_2m(struct ptbl *ptbl, virt_addr_t va, phys_addr_t pa, pte_t flags) {
    const size_t i4 = (va >> 39) & 0x1ffu;
    const size_t i3 = (va >> 30) & 0x1ffu;
    const size_t i2 = (va >> 21) & 0x1ffu;

    struct ptbl *const pdpt = get_or_alloc_table(ptbl, i4, flags);
    if (!pdpt) {
        return false;
    }
    struct ptbl *const pd = get_or_alloc_table(pdpt, i3, flags);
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

virt_addr_t ptbl_map(
    struct ptbl *ptbl, virt_addr_t va, phys_addr_t pa_start, phys_addr_t pa_end, pte_t flags) {
    kassert(pa_end > pa_start);
    kassert(va % PAGE_SIZE == 0);

    if (va == 0) {
        return 0;
    }

    virt_addr_t va_cur = va;
    phys_addr_t pa_cur = pa_start;
    phys_addr_t len = pa_end - pa_start;
    kassert(len % PAGE_SIZE == 0);

    while (len > 0) {
        bool can_use_huge = (len >= HUGE_PAGE_SIZE) && ((va_cur & (HUGE_PAGE_SIZE - 1)) == 0)
            && ((pa_cur & (HUGE_PAGE_SIZE - 1)) == 0);

        if (can_use_huge && map_2m(ptbl, va_cur, pa_cur, flags)) {
            va_cur += HUGE_PAGE_SIZE;
            pa_cur += HUGE_PAGE_SIZE;
            len -= HUGE_PAGE_SIZE;
        } else if (map_4k(ptbl, va_cur, pa_cur, flags)) {
            va_cur += PAGE_SIZE;
            pa_cur += PAGE_SIZE;
            len -= PAGE_SIZE;
        } else {
            goto err;
        }
    }

    return va_cur;

err:
    ptbl_unmap(ptbl, va, va_cur, false);
    return 0;
}

static bool deallocate_pt(phys_addr_t pt_pa) {
    if (deallocate_page(pt_pa)) {
        return true;
    }
    struct ptbl *const pt = (struct ptbl *)phys_to_virt_table(pt_pa);
    memset(pt, 0, sizeof(*pt));
    return false;
}

static bool unmap_table(struct ptbl *ptbl, bool (*deallocate)(phys_addr_t)) {
    bool deallocatable = true;
    for (size_t i = 0; i < PAGETABLE_LENGTH; i++) {
        pte_t *const entry = &ptbl->entries[i];
        if (!(*entry & PTE_FLAG_PRESENT)) {
            continue;
        }

        const phys_addr_t pt_pa = *entry & PTE_MASK_ADDR;
        if ((*entry & PTE_FLAG_HUGE) || deallocate(pt_pa)) {
            *entry = 0;
        } else {
            deallocatable = false;
        }
    }
    return deallocatable;
}

static bool deallocate_pdt(phys_addr_t pd_pa) {
    struct ptbl *const pd = (struct ptbl *)phys_to_virt_table(pd_pa);
    return unmap_table(pd, deallocate_pt) && deallocate_page(pd_pa);
}

static bool deallocate_pdpt(phys_addr_t pdpt_pa) {
    struct ptbl *const pdpt = (struct ptbl *)phys_to_virt_table(pdpt_pa);
    return unmap_table(pdpt, deallocate_pdt) && deallocate_page(pdpt_pa);
}

static virt_addr_t unmap_next(struct ptbl *ptbl, virt_addr_t va, virt_addr_t end) {
    const uint16_t i4 = (va >> 39) & 0x1ffu;
    const uint16_t i3 = (va >> 30) & 0x1ffu;
    const uint16_t i2 = (va >> 21) & 0x1ffu;
    const uint16_t i1 = (va >> 12) & 0x1ffu;

    const virt_addr_t bits4 = 1ull << 39;
    const virt_addr_t bits3 = 1ull << 30;
    const virt_addr_t bits2 = 1ull << 21;
    const virt_addr_t bits1 = 1ull << 12;

    pte_t *const pml4e = &ptbl->entries[i4];
    const bool level4 = (va & (bits4 - 1)) == 0 && end - va >= bits4;
    kassert(!(*pml4e & PTE_FLAG_HUGE), "unexpected huge page");
    if (level4 && (*pml4e & PTE_FLAG_PRESENT) && deallocate_pdpt(*pml4e & PTE_MASK_ADDR)) {
        *pml4e = 0;
    }
    if (!(*pml4e & PTE_FLAG_PRESENT)) {
        return (va + bits4) & ~(bits4 - 1);
    }

    struct ptbl *const pdpt = (struct ptbl *)phys_to_virt_table(*pml4e & PTE_MASK_ADDR);
    pte_t *const pdpe = &pdpt->entries[i3];
    const bool level3 = (va & (bits3 - 1)) == 0 && end - va >= bits3;
    kassert(!(*pdpe & PTE_FLAG_HUGE), "unexpected huge page");
    if (level3 && (*pdpe & PTE_FLAG_PRESENT) && deallocate_pdt(*pdpe & PTE_MASK_ADDR)) {
        *pdpe = 0;
    }
    if (!(*pdpe & PTE_FLAG_PRESENT)) {
        return (va + bits3) & ~(bits3 - 1);
    }

    struct ptbl *const pd = (struct ptbl *)phys_to_virt_table(*pdpe & PTE_MASK_ADDR);
    pte_t *const pde = &pd->entries[i2];
    const bool level2 = (va & (bits2 - 1)) == 0 && end - va >= bits2;
    if (level2 && (*pde & PTE_FLAG_PRESENT)) {
        if ((*pde & PTE_FLAG_HUGE) || deallocate_pt(*pde & PTE_MASK_ADDR)) {
            *pde = 0;
        }
    }
    if (!(*pde & PTE_FLAG_PRESENT)) {
        return (va + bits2) & ~(bits2 - 1);
    }
    if (*pde & PTE_FLAG_HUGE && !expand_hugepage(pde)) {
        return va;
    }

    struct ptbl *const pt = (struct ptbl *)phys_to_virt_table(*pde & PTE_MASK_ADDR);
    pt->entries[i1] = 0;
    return va + bits1;
}

virt_addr_t ptbl_unmap(
    struct ptbl *ptbl, virt_addr_t va_start, virt_addr_t va_end, bool flush_tlb) {
    kassert(va_start % PAGE_SIZE == 0);
    kassert(va_end % PAGE_SIZE == 0);

    const virt_size_t len = va_end - va_start;
    const bool invlpg = flush_tlb && (len < HUGE_PAGE_SIZE);
    virt_addr_t va = va_start;

    while (va != va_end) {
        const virt_addr_t va_next = unmap_next(ptbl, va, va_end);
        if (va_next == va) {
            break;
        }
        if (invlpg) {
            asm_tlb_flush_for(va);
        }
        va = va_next - va < va_end - va ? va_next : va_end;
    }

    if (flush_tlb && !invlpg) {
        asm_write_cr3(asm_read_cr3());
    }
    return va;
}

static void do_direct_map(struct ptbl *ptbl) {
    const struct mmap *const mmap = mmap_get();
    for (size_t i = 0; i < mmap->length; i++) {
        const struct mmap_entry *const entry = &mmap->entries[i];

        phys_addr_t pa_start = entry->range.start;
        phys_size_t pa_end = entry->range.end;

        if (pa_end != 0 && pa_end <= EARLYMAP_END_PHYS) {
            continue;
        }

        if (pa_start < EARLYMAP_END_PHYS) {
            pa_start = EARLYMAP_END_PHYS;
        }

        const virt_addr_t va_start = DIRECT_MAP_START_VIRT + pa_start;
        const virt_addr_t va_end = va_start + (pa_end - pa_start);

        if (va_start < DIRECT_MAP_START_VIRT || va_start >= DIRECT_MAP_END_VIRT) {
            kerror("mm: too much lowmem: [0x%" PRIphys ", 0x%" PRIphys ")", pa_start, pa_end);
            break;
        }

        if (va_end < va_start || va_end > DIRECT_MAP_END_VIRT) {
            // the maximum physical address of the endpoint of direct map
            pa_end = DIRECT_MAP_END_VIRT - DIRECT_MAP_START_VIRT;
        }

        const virt_addr_t result =
            ptbl_map(ptbl, va_start, pa_start, pa_end, PTE_FLAG_PRESENT | PTE_FLAG_WRITABLE);
        kassert(result != 0, "mm: cannot initialize page");

        mmap_extend_tmpalloc(g_mmap_mut, pa_end);
    }
}

void mm_kptbl_init(struct mmap_mut *mut) {
    g_mmap_mut = mut;
    g_is_direct_ready = false;

    const phys_addr_t pml4_pa = allocate_page();
    if (pml4_pa == 0) {
        panic("mm: cannot initialize page");
    }

    struct ptbl *ptbl = (struct ptbl *)phys_to_virt_kernel(pml4_pa);
    memset(ptbl, 0, sizeof(*ptbl));

    // higher half kernel area pdpts
    for (unsigned i = 0; i < PAGETABLE_LENGTH / 2; i++) {
        const phys_addr_t pdpt_pa = allocate_page();
        if (pdpt_pa == 0) {
            panic("mm: cannot initialize page");
        }

        struct ptbl *const pdpt = (struct ptbl *)phys_to_virt_kernel(pdpt_pa);
        memset(pdpt, 0, sizeof(*pdpt));
        ptbl->entries[PAGETABLE_LENGTH / 2 + i] = pdpt_pa | PTE_FLAG_PRESENT | PTE_FLAG_WRITABLE;
    }

    // kernel image
    virt_addr_t va = KERNEL_START_VIRT;

    va = ptbl_map(
        ptbl, va, (phys_addr_t)__kernel_start_lma, (phys_addr_t)__rodata_end_lma, PTE_FLAG_PRESENT);
    kassert(va != 0, "mm: cannot initialize page");

    va = ptbl_map(ptbl, va, (phys_addr_t)__rodata_end_lma, (phys_addr_t)__before_stack_lba,
        PTE_FLAG_PRESENT | PTE_FLAG_WRITABLE);
    kassert(va != 0, "mm: cannot initialize page");

    va = ptbl_map(ptbl, KSTACK_START_VIRT, (phys_addr_t)__stack_bottom_lma,
        (phys_addr_t)__kernel_end_lma, PTE_FLAG_PRESENT | PTE_FLAG_WRITABLE);
    kassert(va != 0, "mm: cannot initialize page");

    // direct map (early)
    va = ptbl_map(
        ptbl, DIRECT_MAP_START_VIRT, 0, EARLYMAP_END_PHYS, PTE_FLAG_PRESENT | PTE_FLAG_WRITABLE);
    kassert(va != 0, "mm: cannot initialize page");

    // update cr3
    // old ptbl points in bootstrap map, which is invalid from now.
    asm_write_cr3(pml4_pa);
    ptbl = (struct ptbl *)phys_to_virt_direct(pml4_pa);
    g_kptbl = ptbl;
    g_is_direct_ready = true;

    // remaining direct map
    do_direct_map(ptbl);
}

void mm_kptbl_finalize_tmpalloc(void) {
    g_mmap_mut = NULL;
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

                ktrivia("%s 0x%016" PRIvirt "-0x%016" PRIvirt " to 0x%" PRIphys "-0x%" PRIphys ": ",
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

        ktrivia("%s %#7x to 0x%" PRIphys ": ", names[depth], idx, pa);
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
