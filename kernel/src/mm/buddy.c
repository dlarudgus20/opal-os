#include <stddef.h>
#include <stdint.h>

#include <kc/kassert.h>
#include <kc/stdlib.h>

#include <opal/mm/mmap.h>
#include <opal/mm/page.h>
#include <opal/mm/buddy.h>

static pfn_t order_pages(uint8_t order) {
    kassert(order < BUDDY_MAX_ORDERS);
    return (pfn_t)1 << order;
}

static bool list_is_empty(struct buddy *buddy, uint8_t order) {
    return linkedlist_is_empty(&buddy->free_list[order]);
}

static bool page_is_usable(pfn_t pfn) {
    if (!pfn_is_valid(pfn)) {
        return false;
    }
    struct page *page = pfn_to_page(pfn);
    return (page->flags & PAGE_FLAG_RESERVED) == 0;
}

static void set_block_free_state(pfn_t pfn, uint8_t order, bool is_free) {
    const pfn_t pages = order_pages(order);
    for (pfn_t i = 0; i < pages; i++) {
        struct page *page = pfn_to_page(pfn + i);
        if (is_free) {
            page->flags |= PAGE_FLAG_BUDDY_FREE;
        } else {
            page->flags &= ~PAGE_FLAG_BUDDY_FREE;
        }
        page->flags &= ~PAGE_FLAG_BUDDY_HEAD;
    }
}

static void list_push(struct buddy *buddy, uint8_t order, pfn_t pfn) {
    struct page *page = pfn_to_page(pfn);
    set_block_free_state(pfn, order, true);
    page->flags |= PAGE_FLAG_BUDDY_FREE | PAGE_FLAG_BUDDY_HEAD;
    page->buddy_order = order;
    linkedlist_push_front(&buddy->free_list[order], &page->buddy_link);
}

static pfn_t list_pop(struct buddy *buddy, uint8_t order) {
    struct linkedlist_link *head_link = linkedlist_pop_front(&buddy->free_list[order]);
    kassert(head_link != NULL);

    struct page *page = container_of(head_link, struct page, buddy_link);
    const pfn_t head = page_to_pfn(page);
    set_block_free_state(head, order, false);
    page->buddy_link = (struct linkedlist_link){ .prev = NULL, .next = NULL };
    page->flags &= ~PAGE_FLAG_BUDDY_HEAD;
    page->buddy_order = 0;
    return head;
}

static bool is_free_head_of_order(pfn_t pfn, uint8_t order) {
    if (!pfn_is_valid(pfn)) {
        return false;
    }

    struct page *page = pfn_to_page(pfn);
    return (page->flags & PAGE_FLAG_BUDDY_FREE) && (page->flags & PAGE_FLAG_BUDDY_HEAD)
        && page->buddy_order == order;
}

static void list_remove(uint8_t order, pfn_t pfn) {
    kassert(is_free_head_of_order(pfn, order));

    struct page *page = pfn_to_page(pfn);
    linkedlist_remove(&page->buddy_link);
    set_block_free_state(pfn, order, false);
    page->buddy_link = (struct linkedlist_link){ .prev = NULL, .next = NULL };
    page->flags &= ~PAGE_FLAG_BUDDY_HEAD;
    page->buddy_order = 0;
}

static void add_range(struct buddy *buddy, pfn_t start, pfn_t end) {
    pfn_t pfn = start;

    while (pfn < end) {
        pfn_t remaining = end - pfn;
        uint8_t order = 0;

        while (order + 1 <= buddy->max_order) {
            pfn_t block = order_pages(order + 1);
            if ((pfn & (block - 1)) != 0 || block > remaining) {
                break;
            }
            order++;
        }

        list_push(buddy, order, pfn);
        buddy->free_pages += order_pages(order);
        pfn += order_pages(order);
    }
}

static void prepare_from_mmap(struct buddy *buddy, const struct mmap *mmap) {
    pfn_t pfn_end = pfn_get_end();

    for (uint32_t i = 0; i < mmap->length; i++) {
        const struct mmap_entry *entry = &mmap->entries[i];

        const pfn_t start = entry->range.start / PAGE_SIZE;
        pfn_t end = entry->range.end / PAGE_SIZE;

        if (end == 0 || end > pfn_end) {
            end = pfn_end;
        }
        if (start >= end) {
            break;
        }

        if (entry->type == MMAP_ENTRY_USABLE) {
            add_range(buddy, start, end);
        } else {
            buddy->reserved_pages += end - start;
        }
    }
}

void buddy_create(struct buddy *buddy, const struct mmap *mmap) {
    for (uint8_t i = 0; i < BUDDY_MAX_ORDERS; i++) {
        linkedlist_init(&buddy->free_list[i]);
    }
    buddy->free_pages = 0;
    buddy->reserved_pages = 0;

    const pfn_t pfn_end = pfn_get_end();
    buddy->max_order = 0;
    while (
        buddy->max_order + 1 < BUDDY_MAX_ORDERS && order_pages(buddy->max_order + 1) <= pfn_end) {
        buddy->max_order++;
    }

    prepare_from_mmap(buddy, mmap);
    buddy->total_pages = buddy->free_pages + buddy->reserved_pages;
}

pfn_t buddy_alloc(struct buddy *buddy, uint8_t order) {
    if (order > buddy->max_order) {
        return PFN_INVALID;
    }

    uint8_t cur = order;
    while (cur <= buddy->max_order && list_is_empty(buddy, cur)) {
        cur++;
    }
    if (cur > buddy->max_order) {
        return PFN_INVALID;
    }

    const pfn_t pfn = list_pop(buddy, cur);
    while (cur > order) {
        cur--;
        const pfn_t buddy_pfn = pfn + order_pages(cur);
        list_push(buddy, cur, buddy_pfn);
    }

    kassert(buddy->free_pages >= order_pages(order));
    buddy->free_pages -= order_pages(order);
    return pfn;
}

void buddy_free(struct buddy *buddy, pfn_t pfn, uint8_t order) {
    kassert(order <= buddy->max_order, "invalid buddy order");
    kassert(page_is_usable(pfn), "pfn is not allocated before");
    kassert((pfn & (order_pages(order) - 1)) == 0, "invalid pfn with requested order");
    kassert((pfn_to_page(pfn)->flags & PAGE_FLAG_BUDDY_FREE) == 0, "pfn is not allocated before");

    const uint8_t req_order = order;

    while (order < buddy->max_order) {
        const pfn_t buddy_pfn = pfn ^ order_pages(order);
        if (buddy_pfn >= pfn_get_end() || !is_free_head_of_order(buddy_pfn, order)) {
            break;
        }

        list_remove(order, buddy_pfn);

        if (buddy_pfn < pfn) {
            pfn = buddy_pfn;
        }
        order++;
    }

    list_push(buddy, order, pfn);
    buddy->free_pages += order_pages(req_order);
}

size_t buddy_get_free_pages(struct buddy *buddy) {
    return buddy->free_pages;
}

size_t buddy_get_total_pages(struct buddy *buddy) {
    return buddy->total_pages;
}

size_t buddy_get_reserved_pages(struct buddy *buddy) {
    return buddy->reserved_pages;
}

uint8_t buddy_get_max_order(struct buddy *buddy) {
    return buddy->max_order;
}
