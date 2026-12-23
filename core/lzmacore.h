/* Memory for liblzma. The makefiles compile liblzma with malloc, calloc and free
 * renamed to these, so that it never uses the C library's. */
#ifndef LZMACORE_H
#define LZMACORE_H
#include <stddef.h>

typedef struct {
    void *(*alloc)(size_t size);  /* NULL on failure */
    void  (*release)(void *ptr);  /* never called with NULL */
} lzmac_allocator;

/* Install allocation hooks. Call once before any other call, never while other
 * tasks are inside the codec. NULL restores the C library, or with
 * LZMAC_NO_STDLIB makes every allocation fail. */
void lzmac_set_allocator(const lzmac_allocator *a);

void *lzmac_malloc(size_t size);
void *lzmac_calloc(size_t n, size_t size);
void  lzmac_free(void *ptr);
#endif
