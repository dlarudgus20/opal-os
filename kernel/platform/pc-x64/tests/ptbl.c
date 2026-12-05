#include <opal/test.h>
#include <opal/mm/mmap.h>

#include <opal/platform/mm/layout.h>
#include <opal/platform/mm/ptbl.h>

static bool direct_map_points_to(phys_addr_t pa) {
    const virt_addr_t va = DIRECT_MAP_START_VIRT + pa;
    const unsigned shifts[] = { 39, 30, 21, 12 };
    const struct ptbl *table = mm_kptbl_get();

    for (size_t level = 0; level < 4; level++) {
        const unsigned shift = shifts[level];
        const pte_t entry = table->entries[(va >> shift) & (PAGETABLE_LENGTH - 1)];
        if (!(entry & PTE_FLAG_PRESENT)) {
            return false;
        }
        if (level == 3 || (entry & PTE_FLAG_HUGE)) {
            if (level == 0) {
                return false;
            }
            const phys_addr_t offset = va & (((virt_addr_t)1 << shift) - 1);
            return ((entry & PTE_MASK_ADDR) + offset) == pa;
        }
        table = (const struct ptbl *)(DIRECT_MAP_START_VIRT + (entry & PTE_MASK_ADDR));
    }
    return false;
}

DEFINE_TEST(mm_ptbl_direct_map_covers_mmap) {
    const struct mmap *const map = mmap_get();
    const phys_addr_t limit = DIRECT_MAP_END_VIRT - DIRECT_MAP_START_VIRT;

    TEST_ASSERT_TRUE(map->entries != NULL);
    TEST_EXPECT_TRUE(direct_map_points_to(0));
    TEST_EXPECT_TRUE(direct_map_points_to(EARLYMAP_END_PHYS - PAGE_SIZE));

    for (uint32_t i = 0; i < map->length; i++) {
        const struct memrange range = map->entries[i].range;
        if (range.begin >= limit) {
            continue;
        }
        const phys_addr_t end = range.end == 0 || range.end > limit ? limit : range.end;
        TEST_EXPECT_TRUE(direct_map_points_to(range.begin));
        TEST_EXPECT_TRUE(direct_map_points_to(end - PAGE_SIZE));
    }
}

DEFINE_TEST(mm_ptbl_lower_half_unmapped) {
    const struct ptbl *const pml4 = mm_kptbl_get();
    for (size_t i = 0; i < PAGETABLE_LENGTH / 2; i++) {
        TEST_EXPECT_EQ(0, pml4->entries[i]);
    }
}
