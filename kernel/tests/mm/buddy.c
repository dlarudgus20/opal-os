#include <opal/test.h>

#include <opal/mm/mm.h>
#include <opal/mm/mmap.h>
#include <opal/mm/page.h>
#include <opal/mm/buddy.h>

#include <opal/platform/asm.h>

DEFINE_TEST(mm_buddy_alloc_free_order0) {
    size_t before = mm_get_buddy_info().free_pages;
    pfn_t pfn = mm_alloc_page(0);
    TEST_ASSERT_FALSE(pfn == PFN_INVALID);
    TEST_EXPECT_EQ(before - 1, mm_get_buddy_info().free_pages);
    mm_free_page(pfn, 0);
    TEST_EXPECT_EQ(before, mm_get_buddy_info().free_pages);
}

DEFINE_TEST(mm_buddy_alloc_free_order1) {
    struct buddy_info before = mm_get_buddy_info();
    if (before.max_order < 1) {
        return;
    }

    pfn_t pfn = mm_alloc_page(1);
    TEST_ASSERT_FALSE(pfn == PFN_INVALID);
    TEST_EXPECT_EQ(before.free_pages - 2, mm_get_buddy_info().free_pages);
    mm_free_page(pfn, 1);
    TEST_EXPECT_EQ(before.free_pages, mm_get_buddy_info().free_pages);
}

DEFINE_TEST(mm_buddy_alloc_invalid_order) {
    uint8_t max_order = mm_get_buddy_info().max_order;
    pfn_t pfn = mm_alloc_page((uint8_t)(max_order + 1));
    TEST_EXPECT_EQ(PFN_INVALID, pfn);
}

DEFINE_TEST(mm_buddy_alloc_returns_valid_aligned_pfn) {
    uint8_t order = mm_get_buddy_info().max_order >= 2 ? 2 : 0;
    pfn_t pfn = mm_alloc_page(order);
    TEST_ASSERT_FALSE(pfn == PFN_INVALID);
    TEST_EXPECT_TRUE(pfn_is_valid(pfn));
    TEST_EXPECT_EQ(0, pfn & (((pfn_t)1 << order) - 1));
    mm_free_page(pfn, order);
}

DEFINE_TEST(mm_buddy_multi_alloc_free_restores_count) {
    size_t before = mm_get_buddy_info().free_pages;
    pfn_t a = mm_alloc_page(0);
    pfn_t b = mm_alloc_page(0);

    TEST_ASSERT_FALSE(a == PFN_INVALID);
    TEST_ASSERT_FALSE(b == PFN_INVALID);
    TEST_EXPECT_FALSE(a == b);
    TEST_EXPECT_EQ(before - 2, mm_get_buddy_info().free_pages);

    mm_free_page(a, 0);
    mm_free_page(b, 0);
    TEST_EXPECT_EQ(before, mm_get_buddy_info().free_pages);
}
