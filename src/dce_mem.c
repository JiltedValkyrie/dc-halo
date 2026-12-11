/* The SH4ZAM bodies behind dce_mem.h. This file keeps the standard names: SH4ZAM hands short
 * and unaligned copies to the C library, which must not come back here. */
#define DCE_MEM_BODY 1
#include "dce_mem.h"

#if defined(_arch_dreamcast) && defined(__sh__)

#include "dce_memfill.h"

void *dce_memcpy_out(void *dst, const void *src, size_t bytes);
void *dce_memmove_out(void *dst, const void *src, size_t bytes);
void *dce_memset_out(void *dst, int value, size_t bytes);

void *dce_memcpy_out(void *dst, const void *src, size_t bytes)
{
    return shz_memcpy(dst, src, bytes);
}

void *dce_memmove_out(void *dst, const void *src, size_t bytes)
{
    return shz_memmove(dst, src, bytes);
}

void *dce_memset_out(void *dst, int value, size_t bytes)
{
    return dce_memset_body(dst, value, bytes);
}

#endif
