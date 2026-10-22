/* Host tests only (tests/test_spawn_tables.py compiles every source of tests/spawn_tables_test.c with -include tests/fail_alloc.h): malloc and calloc go through a hook that
 * fails on demand (fail_alloc_after: the number of calls that still succeed, -1 never fail), so the failure paths of gameplay_copy / ai_state_copy / ai_reset / gameplay_reserve run. */
#ifndef FAIL_ALLOC_H
#define FAIL_ALLOC_H
#include <stdlib.h>
extern int fail_alloc_after;
void *fail_alloc_malloc(size_t size);
void *fail_alloc_calloc(size_t count, size_t size);
#ifndef FAIL_ALLOC_IMPLEMENTATION
#define malloc fail_alloc_malloc
#define calloc fail_alloc_calloc
#endif
#endif
