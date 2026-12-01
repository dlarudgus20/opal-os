#include <kc/kassert.h>
#include <kc/stdlib.h>
#include <kc/string.h>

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

static uint32_t find_entry_after(const struct mmap_mut *mmap, phys_addr_t addr) {
    const struct mmap_entry *left = mmap->entries;
    const struct mmap_entry *right = mmap->entries + mmap->length;
    while (left < right) {
        const struct mmap_entry *mid = left + (right - left) / 2;
        if (mid->range.end != 0 && mid->range.end < addr) {
            left = mid + 1;
        } else if (mid->range.end == 0 || mid->range.end > addr) {
            right = mid;
        } else {
            return mid - mmap->entries;
        }
    }
    return left - mmap->entries;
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

bool mmap_add_entry(struct mmap_mut *mmap, struct memrange to_insert, mmap_entry_type_t type) {
    struct mmap_entry *const entries = mmap->entries;

    // insert entries starting with cursor=to_insert.begin
    // except first iteration, cursor == 0 interpreted as cursor == PHYS_SIZE_MAX+1
    phys_addr_t cursor = to_insert.begin;
    bool cursor_overflow = false;

    // select lowest entry such that cursor <= entry->range.end
    uint32_t index = find_entry_after(mmap, cursor);

    // loop invariants:
    // - L0: index < mmap->length
    // - L1: cursor <= entry.range.end
    // - L2: for all i < index, entries[i].range.end <= cursor
    // - L3: cursor < to_insert.end
    // - L4: below cursor, the map matches the requested insertion result.
    // termination condition:
    // - T1: insert(index, remaining) does not hurt I2 and I3.
    // or
    // - T2: [cursor, to_insert.end) is empty.
    // initial condition:
    // - L0: loop condition
    // - L1: by find_entry_after.
    // - L2: by find_entry_after and I3.
    // - L3: loop condition
    // - L4: cursor == to_insert.begin
    // termination proof:
    // `cursor` never decreases and is <= PHYS_SIZE_MAX+1.
    // Each continuing iteration advances cursor, or keeps it unchanged and advances index.
    // Since index <= MAX_MMAP_ENTRIES, the loop terminates.
    // loop condition soundness:
    // If loop is terminated by L0, T1 holds becuase I2 and I3 are preserved by L2.
    // If loop is terminated by L3, T2 holds.
    while (index < mmap->length && (to_insert.end == 0 || cursor < to_insert.end)) {
        const struct mmap_entry entry = entries[index];

        const struct memrange remaining = { .begin = cursor, .end = to_insert.end };

        struct memrange intersect;
        if (!memrange_intersection(entry.range, remaining, &intersect)) {
            // Case 1: no intersection
            // ...iff entry.range.end <= remaining.begin || remaining.end <= entry.range.begin
            if (entry.range.end == 0 || remaining.begin != entry.range.end) {
                // if the latter is true, I2 and I3 holds by L2 and the if condition.
                break;
            }

            // if the former is true, entry.range.end == cursor by L1.
            // if entry.type == type, do insertion by forward extending.
            if (entry.type == type) {
                phys_addr_t end = remaining.end;
                if (index + 1 < mmap->length) {
                    const phys_addr_t next = entries[index + 1].range.begin;
                    if (end == 0 || next < end) {
                        end = next;
                    }
                }
                entries[index].range.end = end;

                // by extending, I4 can be broken.
                merge_forward(mmap, index);

                // keep L4 and the condition cursor == entries[index].range.end.
                // it can be different to `end` after merge_forward().
                cursor = entries[index].range.end;
            }

            // - L1: by I2 and I3, cursor == entries[index].range.end < entries[index+1].range.end.
            //   if entries[index+1] does not exist, loop terminates.
            // - L2: by L2 and entries[index].range.end == cursor
            // - L3: loop condition
            // - L4: only insertion is in above if block, which keeps L4 by last line.
            index += 1;
            goto checked_continue;
        }

        if (entry.type == type) {
            // Case 2: same-type insertion
            // extends backwards. forward extending is done by Case I in next iteration.
            entries[index].range.begin = MIN(entry.range.begin, remaining.begin);
            cursor = entry.range.end;
            // by extending, I4 can be broken.
            index = merge_backward(mmap, index);
            goto checked_continue;
        }

        // different-type insertion
        if (type == MMAP_ENTRY_USABLE) {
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
        } else if (entry.type != MMAP_ENTRY_USABLE) {
            // Case 4: forbidden overwrite
            return false;
        } else {
            // Case 5: insertion of non-usable entry, overlapping with usable one.
            // must overwrite existing entry.

            // insert before-insertion part of an original entry.
            // this temporarily breaks I2, which immediately restored by following overwrite.
            if (entry.range.begin < intersect.begin) {
                struct memrange new_range = { .begin = entry.range.begin, .end = intersect.begin };
                struct mmap_entry new_entry = { .range = new_range, .type = entry.type };
                if (!mmap_try_insert(mmap, index, &new_entry)) {
                    return false;
                }
                // In the view of the previous entry, I4 is not broken
                // because neither entry.begin nor entry.type is changed.
                // +1 is needed to recover the index to an original usable entry.
                index += 1;
            }

            // overwrite existing entry by intersection part.
            entries[index].range.begin = remaining.begin;
            entries[index].range.end = intersect.end;
            entries[index].type = type;
            // backward-extending down to remaining.begin; I4 can be broken.
            index = merge_backward(mmap, index);

            // insert after-insertion part of an original entry.
            if (intersect.end != 0 && (entry.range.end == 0 || intersect.end < entry.range.end)) {
                struct memrange new_range = { .begin = intersect.end, .end = entry.range.end };
                struct mmap_entry new_entry = { .range = new_range, .type = entry.type };
                if (!mmap_try_insert(mmap, index + 1, &new_entry)) {
                    return false;
                }
                index += 1;
            } else {
                // if there is no after-insertion, I4 can be broken
                // because entry type is changed.
                merge_forward(mmap, index);
            }
        }

        // - L1: cursor = entries[index].range.end < entries[index+1].range.end.
        //   if entries[index+1] does not exist, loop terminates.
        // - L2: by L2 and entries[index].range.end == cursor
        // - L3: this will be checked by loop condition.
        // - L4: both Case 3 and Case 5 work for the [cursor, entries[index].range.end) range.
        cursor = entries[index].range.end;
        index += 1;

checked_continue:
        // Ater first iteration, interpret cursor=0 as PHYS_SIZE_MAX+1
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
