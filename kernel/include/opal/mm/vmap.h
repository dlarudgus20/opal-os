#ifndef OPAL_MM_VMAP_H
#define OPAL_MM_VMAP_H

#include <kc/span.h>

#include <opal/mm/types.h>

void mm_vmap_init(void);
void *mm_vmap_alloc(phys_addr_t pa_start, phys_addr_t pa_end, struct span *va_span_out);
void mm_vmap_free(struct span span);

#endif
