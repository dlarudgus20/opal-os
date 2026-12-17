#include <kc/kassert.h>
#include <kc/string.h>

#include <opal/mm/vmap.h>
#include <opal/mm/memrange.h>
#include <opal/locks/spinlock.h>

#include <opal/platform/mm/layout.h>
#include <opal/platform/mm/ptbl.h>

#define MAX_VMAP_ENTRIES 128

struct vmap_entry {
    virt_addr_t start;
    virt_addr_t end;
};

static struct vmap_entry g_entries[MAX_VMAP_ENTRIES];
static uint32_t g_len;
static DEFINE_SPINLOCK(g_lock);

static void remove_entry(uint32_t index) {
    kassert(index < g_len);
    memmove(&g_entries[index], &g_entries[index + 1], (g_len - index - 1) * sizeof(g_entries[0]));
    g_len--;
}

static void insert_entry(uint32_t index, virt_addr_t start, virt_addr_t end) {
    kassert(g_len < MAX_VMAP_ENTRIES);
    kassert(index <= g_len);
    memmove(&g_entries[index + 1], &g_entries[index], (g_len - index) * sizeof(g_entries[0]));
    g_entries[index] = (struct vmap_entry){ .start = start, .end = end };
    g_len++;
}

void mm_vmap_init(void) {
    g_entries[0] = (struct vmap_entry){ .start = VMAP_START_VIRT, .end = VMAP_END_VIRT };
    g_len = 1;
}

void *mm_vmap_alloc(phys_addr_t pa_start, phys_addr_t pa_end, struct span *va_span_out) {
    kassert(pa_start < pa_end);

    struct memrange range;
    if (!memrange_containing_page(pa_start, pa_end, &range) || range.end == 0) {
        panic("overflow detected");
    }

    const phys_size_t pa_len = range.end - range.start;

    irqsave_t irqsave = irqspin_acquire(&g_lock);
    void *ret = NULL;

    for (uint32_t i = 0; i < g_len; i++) {
        struct vmap_entry *entry = &g_entries[i];
        const virt_addr_t va_start = entry->start;
        const virt_size_t va_len = entry->end - va_start;
        if (va_len < pa_len) {
            continue;
        }

        const virt_addr_t result =
            ptbl_map(mm_kptbl_get(), va_start, range.start, range.end, PTBL_KERNEL | PTBL_WRITABLE);
        if (result == 0) {
            break;
        }

        if (va_len == pa_len) {
            remove_entry(i);
        } else {
            entry->start += pa_len;
        }

        if (va_span_out) {
            *va_span_out = (struct span){
                .ptr = (void *)va_start,
                .size = pa_len,
            };
        }
        ret = (void *)(va_start + (pa_start - range.start));

        break;
    }

    irqspin_release(&g_lock, &irqsave);
    return ret;
}

void mm_vmap_free(struct span span) {
    if (!span.ptr || span.size == 0) {
        return;
    }

    const virt_addr_t start = (virt_addr_t)span.ptr;
    const virt_addr_t end = start + span.size;

    kassert(start % PAGE_SIZE == 0);
    kassert(span.size % PAGE_SIZE == 0);
    kassert(VMAP_START_VIRT <= start && start < VMAP_END_VIRT);
    kassert(span.size <= VMAP_END_VIRT - start);

    irqsave_t irqsave = irqspin_acquire(&g_lock);

    ptbl_unmap(mm_kptbl_get(), start, end, true);

    uint32_t idx = 0;
    while (idx < g_len && g_entries[idx].start < start) {
        idx++;
    }

    if (idx > 0) {
        const struct vmap_entry *prev = &g_entries[idx - 1];
        kassert(prev->end <= start, "double free or overlap detected");
    }
    if (idx < g_len) {
        const struct vmap_entry *next = &g_entries[idx];
        kassert(end <= next->start, "double free or overlap detected");
    }

    const bool merge_prev = idx > 0 && g_entries[idx - 1].end == start;
    const bool merge_next = idx < g_len && (end == g_entries[idx].start);

    if (merge_prev && merge_next) {
        g_entries[idx - 1].end = g_entries[idx].end;
        remove_entry(idx);
    } else if (merge_prev) {
        g_entries[idx - 1].end = end;
    } else if (merge_next) {
        g_entries[idx].start = start;
    } else {
        insert_entry(idx, start, end);
    }

    irqspin_release(&g_lock, &irqsave);
}
