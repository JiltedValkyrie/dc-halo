/* HEAP GATE (docs/plans/FEATURE_GAPS.md F-HEAP-GATE, test image only, SHADERS_TEST=1; empty in a release object): names the caller of the 27,152 B
 * chunks that pile up over plays (her b3 log, HEAPCENSUS: 1, 2, 6). The link wraps malloc, calloc, realloc and memalign (Makefile). One serial row per call in the size
 * window, at most ALLOC_TAG_LOAD_ROWS a load and ALLOC_TAG_ROWS for the whole boot; the address goes through sh-elf-addr2line with the image's ELF. */
#include <stddef.h>
#include <stdio.h>

#if SHADERS_TEST
#define ALLOC_TAG_LO 27000u
#define ALLOC_TAG_HI 27200u
#define ALLOC_TAG_ROWS 40u
#define ALLOC_TAG_LOAD_ROWS 8u

void *__real_malloc(size_t n);
void *__real_calloc(size_t count, size_t size);
void *__real_memalign(size_t align, size_t n);
void *__real_realloc(void *old, size_t n);
void *__real_aligned_alloc(size_t align, size_t n);

static unsigned tag_rows, tag_load, tag_load_rows;
static int tag_busy;   /* printf may allocate */

void alloc_tag_new_load(void) { tag_load++; tag_load_rows = 0; }   /* level.c load_assets */

static void tag(const char *kind, size_t n, void *caller, void *p) {
    if (n < ALLOC_TAG_LO || n > ALLOC_TAG_HI || tag_rows >= ALLOC_TAG_ROWS || tag_load_rows >= ALLOC_TAG_LOAD_ROWS || tag_busy) return;
    tag_busy = 1;
    tag_rows++;
    tag_load_rows++;
    printf("ALLOCTAG load %u %s %lu B caller %p got %p\n", tag_load, kind, (unsigned long)n, caller, p);
    tag_busy = 0;
}

void *__wrap_malloc(size_t n) {
    void *p = __real_malloc(n);
    tag("malloc", n, __builtin_return_address(0), p);
    return p;
}

void *__wrap_calloc(size_t count, size_t size) {
    void *p = __real_calloc(count, size);
    tag("calloc", count * size, __builtin_return_address(0), p);
    return p;
}

void *__wrap_realloc(void *old, size_t n) {
    void *p = __real_realloc(old, n);
    tag("realloc", n, __builtin_return_address(0), p);
    return p;
}

void *__wrap_aligned_alloc(size_t align, size_t n) {
    void *p = __real_aligned_alloc(align, n);
    tag("aligned_alloc", n, __builtin_return_address(0), p);
    return p;
}

void *__wrap_memalign(size_t align, size_t n) {
    void *p = __real_memalign(align, n);
    tag("memalign", n, __builtin_return_address(0), p);
    return p;
}
#endif
