#include <opal/test.h>
#include <opal/mm/tmpalloc.h>

#include "mm/mmap_mut.h"

static struct memrange pages(phys_addr_t begin, phys_addr_t end) {
    return (struct memrange){ .begin = begin * PAGE_SIZE, .end = end * PAGE_SIZE };
}

DEFINE_TEST(mm_mmap_find_usable_inside_entry) {
    struct mmap_entry entries[MAX_MMAP_ENTRIES] = {
        { .range = { PAGE_SIZE, 10 * PAGE_SIZE }, .type = MMAP_ENTRY_USABLE },
    };
    struct mmap_mut map = { .entries = entries, .length = 1 };
    phys_addr_t addr = 0;

    TEST_ASSERT_TRUE(mmap_find_usable(&map, pages(2, 8), &addr));
    TEST_EXPECT_EQ(2 * PAGE_SIZE, addr);
}

DEFINE_TEST(mm_mmap_find_usable_skips_boundary) {
    struct mmap_entry entries[MAX_MMAP_ENTRIES] = {
        { .range = { PAGE_SIZE, 2 * PAGE_SIZE }, .type = MMAP_ENTRY_USABLE },
        { .range = { 2 * PAGE_SIZE, 4 * PAGE_SIZE }, .type = MMAP_ENTRY_RESERVED },
        { .range = { 4 * PAGE_SIZE, 6 * PAGE_SIZE }, .type = MMAP_ENTRY_USABLE },
    };
    struct mmap_mut map = { .entries = entries, .length = 3 };
    phys_addr_t addr = 0;

    TEST_ASSERT_TRUE(mmap_find_usable(&map, pages(2, 6), &addr));
    TEST_EXPECT_EQ(4 * PAGE_SIZE, addr);
    TEST_EXPECT_FALSE(mmap_find_usable(&map, pages(6, 8), &addr));
    TEST_EXPECT_EQ(4 * PAGE_SIZE, addr);
}

DEFINE_TEST(mm_tmpalloc_sequential_pages) {
    struct mmap_entry entries[MAX_MMAP_ENTRIES] = {
        { .range = { PAGE_SIZE, 10 * PAGE_SIZE }, .type = MMAP_ENTRY_USABLE },
    };
    struct mmap_mut map = { .entries = entries, .length = 1 };
    struct tmpalloc ta;
    tmpalloc_init(&ta, &map, pages(2, 8));

    phys_addr_t first = 0;
    phys_addr_t second = 0;
    TEST_ASSERT_TRUE(tmpalloc_alloc_page(&ta, &first));
    TEST_ASSERT_TRUE(tmpalloc_alloc_page(&ta, &second));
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
