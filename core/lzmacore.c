/* Memory for liblzma. No AmigaOS calls: the library installs exec-backed hooks. */
#include <string.h>
#include "lzmacore.h"

static lzmac_allocator hooks;

#ifdef LZMAC_NO_STDLIB
static void *defaultAlloc(size_t size) { (void)size; return NULL; }
static void defaultRelease(void *ptr) { (void)ptr; }
#else
#include <stdlib.h>
static void *defaultAlloc(size_t size) { return malloc(size); }
static void defaultRelease(void *ptr) { free(ptr); }
#endif

void lzmac_set_allocator(const lzmac_allocator *a)
{
    if (a && a->alloc && a->release) hooks = *a;
    else memset(&hooks, 0, sizeof hooks);
}

void *lzmac_malloc(size_t size)
{
    return hooks.alloc ? hooks.alloc(size) : defaultAlloc(size);
}

void *lzmac_calloc(size_t n, size_t size)
{
    void *p;
    if (size && n > (size_t)-1 / size) return NULL;
    p = lzmac_malloc(n * size);
    if (p) memset(p, 0, n * size);
    return p;
}

void lzmac_free(void *ptr)
{
    if (!ptr) return;
    if (hooks.release) hooks.release(ptr);
    else defaultRelease(ptr);
}
