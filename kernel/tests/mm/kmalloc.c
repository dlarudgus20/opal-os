#include <stdint.h>

#include <opal/test.h>
#include <opal/mm/kmalloc.h>
#include <opal/mm/mm.h>

DEFINE_TEST(mm_kmalloc_zero_size) {
    const struct span allocation = kzalloc_span(0);
    TEST_EXPECT_TRUE(allocation.ptr == NULL);
    TEST_EXPECT_EQ(0, allocation.size);
    kfree_span(allocation);
}

DEFINE_TEST(mm_kmalloc_slab_classes) {
    const struct kmalloc_slab_list *const classes = kmalloc_get_slab_list();
    const size_t free_before = mm_get_buddy_info().free_pages;
    TEST_ASSERT_TRUE(classes->count > 0);

    for (size_t i = 0; i < classes->count; i++) {
        const size_t request = i == 0 ? 1 : (size_t)classes->sizes[i - 1] + 1;
        const struct span allocation = kzalloc_span(request);
        TEST_ASSERT_TRUE(allocation.ptr != NULL);
        TEST_EXPECT_EQ(classes->sizes[i], allocation.size);
        TEST_EXPECT_EQ(0, (uintptr_t)allocation.ptr & (KMALLOC_ALIGN - 1));

        const uint8_t *const bytes = allocation.ptr;
        TEST_EXPECT_EQ(0, bytes[0]);
        TEST_EXPECT_EQ(0, bytes[request - 1]);
        kfree_span(allocation);
    }

    TEST_EXPECT_EQ(free_before, mm_get_buddy_info().free_pages);

    uint8_t *const ptr = kzalloc(17);
    TEST_ASSERT_TRUE(ptr != NULL);
    TEST_EXPECT_EQ(0, ptr[0]);
    TEST_EXPECT_EQ(0, ptr[16]);
    kfree(ptr, 17);
    TEST_EXPECT_EQ(free_before, mm_get_buddy_info().free_pages);
}

DEFINE_TEST(mm_kmalloc_page_allocations) {
    const struct kmalloc_slab_list *const classes = kmalloc_get_slab_list();
    TEST_ASSERT_TRUE(classes->count > 0);
    const size_t first_large = (size_t)classes->sizes[classes->count - 1] + 1;
    TEST_ASSERT_TRUE(first_large <= PAGE_SIZE);

    const size_t requests[] = { first_large, PAGE_SIZE + 1, KMALLOC_MAX_SIZE };
    const size_t capacities[] = { PAGE_SIZE, 2 * PAGE_SIZE, KMALLOC_MAX_SIZE };

    for (size_t i = 0; i < sizeof(requests) / sizeof(requests[0]); i++) {
        const size_t free_before = mm_get_buddy_info().free_pages;
        const struct span allocation = kzalloc_span(requests[i]);
        TEST_ASSERT_TRUE(allocation.ptr != NULL);
        TEST_EXPECT_EQ(capacities[i], allocation.size);
        TEST_EXPECT_EQ(0, (uintptr_t)allocation.ptr & (PAGE_SIZE - 1));
        TEST_EXPECT_EQ(free_before - capacities[i] / PAGE_SIZE, mm_get_buddy_info().free_pages);

        const uint8_t *const bytes = allocation.ptr;
        TEST_EXPECT_EQ(0, bytes[0]);
        TEST_EXPECT_EQ(0, bytes[requests[i] - 1]);
        kfree_span(allocation);
        TEST_EXPECT_EQ(free_before, mm_get_buddy_info().free_pages);
    }
}
