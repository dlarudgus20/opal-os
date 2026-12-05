#include <opal/test.h>
#include <opal/mm/mmap.h>

static struct memrange pages(phys_addr_t begin, phys_addr_t end) {
    return (struct memrange){ .begin = begin * PAGE_SIZE, .end = end * PAGE_SIZE };
}

DEFINE_TEST(mm_mmap_find_usable_inside_entry) {
    struct mmap_entry entries[MAX_MMAP_ENTRIES] = {
        { .range = { PAGE_SIZE, 10 * PAGE_SIZE }, .type = MMAP_ENTRY_USABLE },
    };
    struct mmap_mut map = { .entries = entries, .length = 1 };

    struct memrange range = pages(2, 8);
    TEST_ASSERT_TRUE(mmap_find_usable(&map, &range));
    TEST_EXPECT_EQ(2 * PAGE_SIZE, range.begin);
    TEST_EXPECT_EQ(8 * PAGE_SIZE, range.end);
}

DEFINE_TEST(mm_mmap_find_usable_skips_boundary) {
    struct mmap_entry entries[MAX_MMAP_ENTRIES] = {
        { .range = { PAGE_SIZE, 2 * PAGE_SIZE }, .type = MMAP_ENTRY_USABLE },
        { .range = { 2 * PAGE_SIZE, 4 * PAGE_SIZE }, .type = MMAP_ENTRY_RESERVED },
        { .range = { 4 * PAGE_SIZE, 6 * PAGE_SIZE }, .type = MMAP_ENTRY_USABLE },
    };
    struct mmap_mut map = { .entries = entries, .length = 3 };

    struct memrange range = pages(2, 6);
    TEST_ASSERT_TRUE(mmap_find_usable(&map, &range));
    TEST_EXPECT_EQ(4 * PAGE_SIZE, range.begin);
    TEST_EXPECT_EQ(6 * PAGE_SIZE, range.end);
    range = pages(6, 8);
    TEST_EXPECT_FALSE(mmap_find_usable(&map, &range));
    TEST_EXPECT_EQ(6 * PAGE_SIZE, range.begin);
    TEST_EXPECT_EQ(8 * PAGE_SIZE, range.end);
}

DEFINE_TEST(mm_tmpalloc_stops_at_allowed_end) {
    struct mmap_entry entries[MAX_MMAP_ENTRIES] = {
        { .range = { PAGE_SIZE, 10 * PAGE_SIZE }, .type = MMAP_ENTRY_USABLE },
    };
    struct mmap_mut map = { .entries = entries, .length = 1, .tmpalloc_range = pages(2, 4) };
    phys_addr_t addr = 0;

    TEST_ASSERT_EQ(2, mmap_tmpalloc_pages(&map, 8, &addr));
    TEST_EXPECT_EQ(2 * PAGE_SIZE, addr);
    TEST_EXPECT_EQ(0, mmap_tmpalloc_pages(&map, 1, &addr));
    TEST_EXPECT_EQ(2 * PAGE_SIZE, addr);
    TEST_ASSERT_EQ(3, map.length);
    TEST_EXPECT_EQ(4 * PAGE_SIZE, entries[1].range.end);
    TEST_EXPECT_EQ(4 * PAGE_SIZE, entries[2].range.begin);
}

DEFINE_TEST(mm_tmpalloc_sequential_pages) {
    struct mmap_entry entries[MAX_MMAP_ENTRIES] = {
        { .range = { PAGE_SIZE, 10 * PAGE_SIZE }, .type = MMAP_ENTRY_USABLE },
    };
    struct mmap_mut map = { .entries = entries, .length = 1, .tmpalloc_range = pages(2, 8) };

    phys_addr_t first = 0;
    phys_addr_t second = 0;
    TEST_ASSERT_TRUE(mmap_tmpalloc_pages(&map, 1, &first));
    TEST_ASSERT_TRUE(mmap_tmpalloc_pages(&map, 1, &second));
    TEST_EXPECT_EQ(2 * PAGE_SIZE, first);
    TEST_EXPECT_EQ(3 * PAGE_SIZE, second);
    TEST_ASSERT_EQ(3, map.length);
    TEST_EXPECT_EQ(MMAP_ENTRY_USABLE, entries[0].type);
    TEST_EXPECT_EQ(PAGE_SIZE, entries[0].range.begin);
    TEST_EXPECT_EQ(2 * PAGE_SIZE, entries[0].range.end);
    TEST_EXPECT_EQ(MMAP_ENTRY_TMPALLOC, entries[1].type);
    TEST_EXPECT_EQ(2 * PAGE_SIZE, entries[1].range.begin);
    TEST_EXPECT_EQ(4 * PAGE_SIZE, entries[1].range.end);
    TEST_EXPECT_EQ(MMAP_ENTRY_USABLE, entries[2].type);
    TEST_EXPECT_EQ(4 * PAGE_SIZE, entries[2].range.begin);
    TEST_EXPECT_EQ(10 * PAGE_SIZE, entries[2].range.end);
}

DEFINE_TEST(mm_tmpalloc_exhaustion_compacts_map) {
    const phys_addr_t high_a = 0x40000000;
    const phys_addr_t high_b = 0x80000000;
    struct mmap_entry entries[MAX_MMAP_ENTRIES] = {
        { .range = { 6 * PAGE_SIZE, 7 * PAGE_SIZE }, .type = MMAP_ENTRY_TMPALLOC },
        { .range = { 7 * PAGE_SIZE, 9 * PAGE_SIZE }, .type = MMAP_ENTRY_USABLE },
        { .range = { high_a, high_a + PAGE_SIZE }, .type = MMAP_ENTRY_USABLE },
        { .range = { high_b, high_b + PAGE_SIZE }, .type = MMAP_ENTRY_USABLE },
    };
    struct mmap_mut map = { .entries = entries, .length = 4, .tmpalloc_range = pages(7, 9) };
    phys_addr_t addr;

    TEST_ASSERT_TRUE(mmap_tmpalloc_pages(&map, 1, &addr));
    TEST_EXPECT_EQ(7 * PAGE_SIZE, addr);
    TEST_ASSERT_TRUE(mmap_tmpalloc_pages(&map, 1, &addr));
    TEST_EXPECT_EQ(8 * PAGE_SIZE, addr);
    TEST_EXPECT_FALSE(mmap_tmpalloc_pages(&map, 1, &addr));

    TEST_ASSERT_EQ(3, map.length);
    TEST_EXPECT_EQ(MMAP_ENTRY_TMPALLOC, entries[0].type);
    TEST_EXPECT_EQ(9 * PAGE_SIZE, entries[0].range.end);
    TEST_EXPECT_EQ(high_a, entries[1].range.begin);
    TEST_EXPECT_EQ(high_b, entries[2].range.begin);
}

DEFINE_TEST(mm_tmpalloc_extension_skips_gap) {
    struct mmap_entry entries[MAX_MMAP_ENTRIES] = {
        { .range = { PAGE_SIZE, 2 * PAGE_SIZE }, .type = MMAP_ENTRY_USABLE },
        { .range = { 5 * PAGE_SIZE, 7 * PAGE_SIZE }, .type = MMAP_ENTRY_USABLE },
    };
    struct mmap_mut map = { .entries = entries, .length = 2, .tmpalloc_range = pages(1, 2) };
    phys_addr_t addr;

    TEST_ASSERT_TRUE(mmap_tmpalloc_pages(&map, 1, &addr));
    TEST_EXPECT_EQ(PAGE_SIZE, addr);
    TEST_EXPECT_FALSE(mmap_tmpalloc_pages(&map, 1, &addr));

    TEST_ASSERT_TRUE(mmap_extend_tmpalloc(&map, 7 * PAGE_SIZE));
    TEST_ASSERT_TRUE(mmap_tmpalloc_pages(&map, 1, &addr));
    TEST_EXPECT_EQ(5 * PAGE_SIZE, addr);
    TEST_ASSERT_TRUE(mmap_tmpalloc_pages(&map, 1, &addr));
    TEST_EXPECT_EQ(6 * PAGE_SIZE, addr);
    TEST_EXPECT_FALSE(mmap_tmpalloc_pages(&map, 1, &addr));
    TEST_EXPECT_FALSE(mmap_extend_tmpalloc(&map, 6 * PAGE_SIZE));
    TEST_EXPECT_EQ(7 * PAGE_SIZE, map.tmpalloc_range.end);
}

DEFINE_TEST(mm_mmap_same_type_insert_keeps_tail) {
    struct mmap_entry entries[MAX_MMAP_ENTRIES] = {
        { .range = { PAGE_SIZE, 5 * PAGE_SIZE }, .type = MMAP_ENTRY_USABLE },
    };
    struct mmap_mut map = { .entries = entries, .length = 1 };

    TEST_ASSERT_TRUE(mmap_add_entry(&map, pages(2, 3), MMAP_ENTRY_USABLE));
    TEST_ASSERT_EQ(1, map.length);
    TEST_EXPECT_EQ(PAGE_SIZE, entries[0].range.begin);
    TEST_EXPECT_EQ(5 * PAGE_SIZE, entries[0].range.end);
}

DEFINE_TEST(mm_mmap_reserve_extends_past_usable) {
    struct mmap_entry entries[MAX_MMAP_ENTRIES] = {
        { .range = { PAGE_SIZE, 2 * PAGE_SIZE }, .type = MMAP_ENTRY_USABLE },
    };
    struct mmap_mut map = { .entries = entries, .length = 1 };

    TEST_ASSERT_TRUE(mmap_add_entry(&map, pages(1, 3), MMAP_ENTRY_RESERVED));
    TEST_ASSERT_EQ(1, map.length);
    TEST_EXPECT_EQ(MMAP_ENTRY_RESERVED, entries[0].type);
    TEST_EXPECT_EQ(PAGE_SIZE, entries[0].range.begin);
    TEST_EXPECT_EQ(3 * PAGE_SIZE, entries[0].range.end);
}

DEFINE_TEST(mm_mmap_unbounded_usable_keeps_reserved_tail) {
    struct mmap_entry entries[MAX_MMAP_ENTRIES] = {
        { .range = { PAGE_SIZE, 0 }, .type = MMAP_ENTRY_RESERVED },
    };
    struct mmap_mut map = { .entries = entries, .length = 1 };

    TEST_ASSERT_TRUE(mmap_add_entry(&map, pages(0, 0), MMAP_ENTRY_USABLE));
    TEST_ASSERT_EQ(2, map.length);
    TEST_EXPECT_EQ(MMAP_ENTRY_USABLE, entries[0].type);
    TEST_EXPECT_EQ(0, entries[0].range.begin);
    TEST_EXPECT_EQ(PAGE_SIZE, entries[0].range.end);
    TEST_EXPECT_EQ(MMAP_ENTRY_RESERVED, entries[1].type);
    TEST_EXPECT_EQ(PAGE_SIZE, entries[1].range.begin);
    TEST_EXPECT_EQ(0, entries[1].range.end);
}
