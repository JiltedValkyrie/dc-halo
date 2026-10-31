#ifndef HALO_HEAP_PROBE_H
#define HALO_HEAP_PROBE_H
#include <stddef.h>

/* RAM diet D0 (docs/archive/campaign/RAM_DEGRADE_LADDER.md): the largest block one malloc can take now. newlib's mallinfo (KOS links newlib malloc over
 * mm_sbrk) gives the total free bytes (fordblks), the free chunk count (ordblks) and the top chunk (keepcost), never the biggest hole, and the
 * sfx block reads, the .dcm mover and the render buffers each need ONE contiguous block. So the level asks fits(n * step) for a bounded binary
 * search between step and hi: at most about log2(hi / step) + 1 tries (12.5 MB / 4 KB: 12). fits must leave the heap as it found it
 * (malloc then free at once). A heap where fits(step) fails reports 0. Pure: the host test drives it with a fake heap. */
static inline size_t heap_probe_largest(size_t step, size_t hi, int (*fits)(size_t bytes, void *user), void *user) {
    if (!step || !fits || hi < step) return 0;
    size_t lo = 0, top = hi / step;   /* lo: steps known to fit (0 always does), top: the most steps worth trying */
    while (lo < top) {
        size_t mid = lo + (top - lo + 1) / 2;
        if (fits(mid * step, user)) lo = mid;
        else top = mid - 1;
    }
    return lo * step;
}

#endif
