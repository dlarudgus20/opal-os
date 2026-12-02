#include <opal/test.h>
#include <opal/mm/memrange.h>

DEFINE_TEST(mm_memrange_page_boundaries) {
    const phys_addr_t last_page = PHYS_ADDR_MAX & ~(phys_addr_t)(PAGE_SIZE - 1);
    struct memrange range = { .begin = PAGE_SIZE, .end = 2 * PAGE_SIZE };

    TEST_EXPECT_FALSE(memrange_covered_page(1, 2, &range));
    TEST_EXPECT_EQ(PAGE_SIZE, range.begin);
    TEST_EXPECT_EQ(2 * PAGE_SIZE, range.end);

    TEST_ASSERT_TRUE(memrange_containing_page(PHYS_ADDR_MAX - 1, PHYS_ADDR_MAX, &range));
    TEST_EXPECT_EQ(last_page, range.begin);
    TEST_EXPECT_EQ(0, range.end);

    TEST_EXPECT_FALSE(memrange_covered_page(PHYS_ADDR_MAX, 0, &range));
    TEST_EXPECT_EQ(last_page, range.begin);
    TEST_EXPECT_EQ(0, range.end);
}
