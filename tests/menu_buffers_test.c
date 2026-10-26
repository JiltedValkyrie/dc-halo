/* src/menu_buffers.h on the host: the slots of the menu and credits buffers (F1-F4) and release_menu_buffers' report. tests/test_menu_buffers.py compiles and runs it. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "menu_buffers.h"

static int alloc_calls, alloc_fail;
static void *fake_alloc(size_t bytes) {
    alloc_calls++;
    return alloc_fail ? NULL : malloc(bytes);
}

/* a pretend heap: free RAM is a counter the fake owners move, as sys_free_ram moves when a block is freed */
static size_t heap_free = 1000 * 1024;
static size_t fake_free_ram(void) { return heap_free; }

static mb_slot_t slot_a, slot_b;   /* audio fill buffer, credits music buffer */
static int stream_live;
static size_t release_a(void) {
    if (stream_live) return 0;   /* a live stream still reads it (audio_release_buffers) */
    const size_t n = mb_slot_release(&slot_a);
    heap_free += n;
    return n;
}
static size_t release_b(void) {
    const size_t n = mb_slot_release(&slot_b);
    heap_free += n;
    return n;
}

int main(void) {
    mb_slot_t s = { NULL, 0 };
    /* acquire: taken, the same size again is the same block, another size is refused, the allocator is not called twice */
    assert(mb_slot_acquire(&s, 65536, fake_alloc) == 1 && s.p && s.bytes == 65536 && alloc_calls == 1);
    void *first = s.p;
    assert(mb_slot_acquire(&s, 65536, fake_alloc) == 1 && s.p == first && alloc_calls == 1);
    assert(mb_slot_acquire(&s, 4096, fake_alloc) == 0 && s.p == first);
    /* release: the bytes back, NULL after, and a second release is a no-op (idempotent) */
    assert(mb_slot_release(&s) == 65536 && s.p == NULL && s.bytes == 0);
    assert(mb_slot_release(&s) == 0 && s.p == NULL);
    /* allocation failure at screen entry: refused, the slot stays NULL (the caller skips the effect), release frees nothing and does not crash */
    alloc_fail = 1;
    assert(mb_slot_acquire(&s, 131072, fake_alloc) == 0 && s.p == NULL && s.bytes == 0);
    assert(mb_slot_release(&s) == 0);
    alloc_fail = 0;

    /* release_menu_buffers shape: two owners, the report and the serial row */
    static const mb_owner_t owners[] = { { "audio fill buffer", release_a }, { "credits", release_b } };
    assert(mb_slot_acquire(&slot_a, 65536, fake_alloc) && mb_slot_acquire(&slot_b, 131072 + 65536, fake_alloc));
    heap_free = 1000 * 1024;
    stream_live = 1;   /* the viewer / OUTPOST preview: the stream keeps the audio buffer */
    mb_report_t r = mb_release_all(owners, 2, fake_free_ram);
    assert(r.released == 131072 + 65536 && slot_a.p != NULL && slot_b.p == NULL);
    assert(r.after - r.before == r.released);
    stream_live = 0;
    r = mb_release_all(owners, 2, fake_free_ram);   /* the stream ended: the audio buffer goes now */
    assert(r.released == 65536 && slot_a.p == NULL && slot_b.p == NULL);
    const size_t settled = heap_free;
    r = mb_release_all(owners, 2, fake_free_ram);   /* idempotent: nothing held, nothing freed, the heap is where it was */
    assert(r.released == 0 && r.before == settled && r.after == settled && heap_free == settled);
    r = mb_release_all(owners, 2, fake_free_ram);
    assert(r.released == 0 && slot_a.p == NULL && slot_b.p == NULL);

    char row[128];
    const mb_report_t shown = { 5000 * 1024, 6024 * 1024, 1048576 };
    mb_format_row(row, sizeof(row), &shown);
    assert(strcmp(row, "HEAP menu buffers: free before 5000 KB, after 6024 KB (released 1048576 B)") == 0);
    mb_report_t none = mb_release_all(owners, 0, NULL);   /* no owners, no free_ram hook: all zero, no crash */
    assert(none.before == 0 && none.after == 0 && none.released == 0);

    puts("menu buffers ok");
    return 0;
}
