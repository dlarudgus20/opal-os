#include <kc/kassert.h>
#include <kc/stdlib.h>
#include <kc/string.h>

#include <opal/mm/mmap.h>

#include "mmap_mut.h"

// mmap_mut requires these invariants:
// - I1: every entries are non-empty and page-aligned. (struct memrange)
// - I2: every entries are non-overlapping.
// - I3: every entries are sorted.
// - I4: mergeable entries do not exist.
//   - adjacent entries with same type can be merged.

static bool mmap_try_insert(struct mmap_mut *mmap, size_t idx, const struct mmap_entry *entry) {
    if (mmap->length >= MAX_MMAP_ENTRIES) {
        return false;
    }

    memmove(&mmap->entries[idx + 1], &mmap->entries[idx],
        (mmap->length - idx) * sizeof(struct mmap_entry));

    mmap->entries[idx] = *entry;
    mmap->length++;
    return true;
}

static void mmap_remove_range(struct mmap_mut *mmap, size_t begin, size_t end) {
    kassert(begin <= end);
    kassert(end <= mmap->length);

    if (begin == mmap->length) {
        return;
    }

    memmove(&mmap->entries[begin], &mmap->entries[end],
        (mmap->length - end) * sizeof(struct mmap_entry));

    mmap->length -= end - begin;
}

static int entry_cmp_end(const void *a, const void *b) {
    const phys_addr_t *key = a;
    const struct mmap_entry *elem = b;
    const phys_addr_t end = elem->range.end;
    if (end == 0) {
        return -1;
    }
    return (*key > end) - (*key < end);
}

bool mmap_find_usable(struct mmap_mut *mmap, struct memrange *range) {
    const struct memrange requested = *range;

    const phys_addr_t key = requested.begin + 1;
    struct mmap_entry *const first_entry =
        binary_search(&key, mmap->entries, mmap->length, sizeof(*mmap->entries), entry_cmp_end);

    uint32_t index = first_entry - mmap->entries;

    for (; index < mmap->length; index++) {
        const struct mmap_entry entry = mmap->entries[index];
        if (requested.end != 0 && entry.range.begin >= requested.end) {
            return false;
        }
        if (entry.type != MMAP_ENTRY_USABLE) {
            continue;
        }

        if (memrange_intersection(requested, entry.range, range)) {
            return true;
        }
    }
    return false;
}

static bool can_merge(const struct mmap_mut *mmap, uint32_t prev, uint32_t next) {
    const struct mmap_entry *p = &mmap->entries[prev];
    const struct mmap_entry *n = &mmap->entries[next];
    return p->range.end == n->range.begin && p->type == n->type;
}

static void merge_forward(struct mmap_mut *mmap, uint32_t index) {
    uint32_t at = index + 1;
    while (at < mmap->length && can_merge(mmap, index, at)) {
        mmap->entries[index].range.end = mmap->entries[at].range.end;
        at++;
    }
    mmap_remove_range(mmap, index + 1, at);
}

static uint32_t merge_backward(struct mmap_mut *mmap, uint32_t index) {
    uint32_t at = index;
    while (at > 0 && can_merge(mmap, at - 1, index)) {
        at--;
        mmap->entries[index].range.begin = mmap->entries[at].range.begin;
    }
    mmap_remove_range(mmap, at, index);
    return at;
}

static phys_addr_t extend_forward(struct mmap_mut *mmap, uint32_t index, phys_addr_t end);

static bool overwrite_usable(
    struct mmap_mut *mmap, uint32_t *index, struct memrange range, mmap_entry_type_t type);

bool mmap_add_entry(struct mmap_mut *mmap, struct memrange to_insert, mmap_entry_type_t type) {
    struct mmap_entry *const entries = mmap->entries;

    // insert entries starting with cursor=to_insert.begin
    // except first iteration, cursor == 0 interpreted as cursor == PHYS_SIZE_MAX+1
    phys_addr_t cursor = to_insert.begin;
    bool cursor_overflow = false;

    // find the lowest entry such that cursor <= entry->range.end
    struct mmap_entry *const first_entry =
        binary_search(&cursor, entries, mmap->length, sizeof(*entries), entry_cmp_end);
    uint32_t index = first_entry - entries;

    // loop invariants:
    // - L0: index < mmap->length
    // - L1: cursor <= entry.range.end
    // - L2: for all i < index, entries[i].range.end <= cursor
    // - L3: cursor < to_insert.end
    // - L4: below cursor, the map matches the requested insertion result.
    // In this proof, a range end of 0 means one past the physical address space.
    // termination condition:
    // - T1: insert(index, remaining) does not hurt I2 and I3.
    // or
    // - T2: [cursor, to_insert.end) is empty.
    // initial condition:
    // - L0: loop condition
    // - L1: by binary_search.
    // - L2: by binary_search and I3.
    // - L3: loop condition
    // - L4: cursor == to_insert.begin
    // termination proof:
    // `cursor` never decreases and is <= PHYS_SIZE_MAX+1.
    // Each continuing iteration advances cursor, or keeps it unchanged and advances index.
    // Since index <= MAX_MMAP_ENTRIES, the loop terminates.
    // loop condition soundness:
    // If loop is terminated by L0, T1 holds becuase I2 and I3 are preserved by L2.
    // If loop is terminated by L3, T2 holds.
    // If Case 1 breaks, (2) and L2 establish T1.
    while (index < mmap->length && (to_insert.end == 0 || cursor < to_insert.end)) {
        const struct mmap_entry entry = entries[index];

        const struct memrange remaining = { .begin = cursor, .end = to_insert.end };

        struct memrange intersect;
        if (!memrange_intersection(entry.range, remaining, &intersect)) {
            // Case 1: no intersection
            // ...iff entry.range.end <= remaining.begin (1)
            // ...or remaining.end <= entry.range.begin (2)

            if (entry.range.end == 0 || remaining.begin != entry.range.end) {
                // By L1, (1) requires entry.range.end == cursor; thus (2) holds here.
                // L2 places the remaining range between the previous and current entries.
                break;
            }

            // Here (1) holds with entry.range.end == cursor.
            // if entry.type == type, do insertion by forward extending.
            if (entry.type == type) {
                cursor = extend_forward(mmap, index, remaining.end);
            }

            // - L1: by I2 and I3, cursor == entries[index].range.end < entries[index+1].range.end.
            //   if entries[index+1] does not exist, loop terminates.
            // - L2: by L2 and entries[index].range.end == cursor
            // - L3: loop condition
            // - L4: only insertion is in above if block, which keeps L4 by last line.
            index++;
        } else if (entry.type == type) {
            // Case 2: same-type insertion
            // insert by extending.

            entries[index].range.begin = MIN(entry.range.begin, remaining.begin);
            cursor = extend_forward(mmap, index, remaining.end);

            // by extending, I4 can be broken.
            // merge_forward() is done by extend_forward()
            index = merge_backward(mmap, index);
            // The merged entry ends at cursor, restoring L2 and L4 below cursor.
        } else if (type == MMAP_ENTRY_USABLE) {
            // Case 3: insertion of usable entry, overlapping with non-usable one.
            // must keep existing entry - insert before it.

            if (remaining.begin < intersect.begin) {
                struct memrange new_range = { .begin = remaining.begin, .end = intersect.begin };
                struct mmap_entry new_entry = { .range = new_range, .type = type };
                if (!mmap_try_insert(mmap, index, &new_entry)) {
                    return false;
                }
                // inserting before can break I4.
                // +1 is needed to recover the index to an original non-usable entry.
                index = merge_backward(mmap, index) + 1;
            }

            // Skip the protected entry; its end is the next unprocessed address.
            cursor = entries[index++].range.end;
        } else if (entry.type != MMAP_ENTRY_USABLE) {
            // Case 4: forbidden overwrite
            return false;
        } else {
            // Case 5: insertion of non-usable entry, overlapping with usable one.
            // must overwrite existing entry.

            const struct memrange range = { .begin = remaining.begin, .end = intersect.end };
            if (!overwrite_usable(mmap, &index, range, type)) {
                return false;
            }

            // The helper leaves index at the last piece handled, so its end restores L2 and L4.
            cursor = entries[index++].range.end;
        }

        // After first iteration, interpret cursor=0 as PHYS_SIZE_MAX+1
        // this is sound because cursor is strictly increasing
        // before next iteration in most cases.
        // The only exception is Case 1, where loop is terminated
        // or cursor is the end of an entry so it cannot be 0.
        if (cursor == 0) {
            cursor_overflow = true;
            break;
        }
    }

    // If loop is terminated by T2, we are done.
    // If loop is terminated by T1, insert(index, remaining) does not hurt I1-I3.
    if (!cursor_overflow && (to_insert.end == 0 || cursor < to_insert.end)) {
        struct memrange remaining = { .begin = cursor, .end = to_insert.end };
        struct mmap_entry new_entry = { .range = remaining, .type = type };
        if (!mmap_try_insert(mmap, index, &new_entry)) {
            return false;
        }
        // recover I4 by two-sided merge.
        merge_forward(mmap, index);
        index = merge_backward(mmap, index);
    }

    return true;
}

static phys_addr_t extend_forward(struct mmap_mut *mmap, uint32_t index, phys_addr_t end) {
    struct mmap_entry *const entries = mmap->entries;

    const phys_addr_t old_end = entries[index].range.end;
    if (old_end == 0 || (end != 0 && old_end > end)) {
        end = old_end;
    }

    if (index + 1 < mmap->length) {
        const phys_addr_t next = entries[index + 1].range.begin;
        if (end == 0 || next < end) {
            end = next;
        }
    }
    entries[index].range.end = end;

    // by extending, I4 can be broken.
    merge_forward(mmap, index);

    return entries[index].range.end;
}

static bool overwrite_usable(
    struct mmap_mut *mmap, uint32_t *index, struct memrange range, mmap_entry_type_t type) {
    struct mmap_entry *const entries = mmap->entries;

    uint32_t idx = *index;
    const struct mmap_entry original = entries[*index];

    // insert before-insertion part of an original entry.
    // this temporarily breaks I2, which immediately restored by following overwrite.
    if (original.range.begin < range.begin) {
        struct memrange new_range = { .begin = original.range.begin, .end = range.begin };
        struct mmap_entry new_entry = { .range = new_range, .type = original.type };
        if (!mmap_try_insert(mmap, idx, &new_entry)) {
            return false;
        }
        // In the view of the previous entry, I4 is not broken
        // because neither entry.begin nor entry.type is changed.
        // +1 is needed to recover the index to an original usable entry.
        idx++;
    }

    // overwrite existing entry by intersection part.
    entries[idx].range = range;
    entries[idx].type = type;
    // backward-extending down to remaining.begin; I4 can be broken.
    idx = merge_backward(mmap, idx);

    // insert after-insertion part of an original entry.
    if (range.end != 0 && (original.range.end == 0 || range.end < original.range.end)) {
        struct mmap_entry new_entry = original;
        new_entry.range.begin = range.end;
        if (!mmap_try_insert(mmap, idx + 1, &new_entry)) {
            return false;
        }
        idx++;
    } else {
        // if there is no after-insertion, I4 can be broken
        // because entry type is changed.
        merge_forward(mmap, idx);
    }

    *index = idx;
    return true;
}

size_t mmap_tmpalloc_pages(struct mmap_mut *mmap, size_t count, phys_addr_t *out) {
    kassert(count > 0);

    struct memrange usable = mmap->tmpalloc_range;
    if (!mmap_find_usable(mmap, &usable)) {
        return 0;
    }

    size_t pages = (usable.end - usable.begin) / PAGE_SIZE;
    pages = MIN(pages, count);

    phys_addr_t end = usable.begin + pages * PAGE_SIZE;
    if (end < usable.begin) {
        end = 0;
    }

    struct memrange alloc = { .begin = usable.begin, .end = end };
    if (!mmap_add_entry(mmap, alloc, MMAP_ENTRY_TMPALLOC)) {
        return 0;
    }

    *out = alloc.begin;
    return pages;
}

bool mmap_extend_tmpalloc(struct mmap_mut *mmap, phys_addr_t new_end) {
    const phys_addr_t old = mmap->tmpalloc_range.end;
    if (old == new_end || old == 0 || old >= new_end) {
        return false;
    }
    mmap->tmpalloc_range.end = new_end;
    return true;
}
