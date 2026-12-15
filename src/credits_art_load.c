#include "credits_art_load.h"
#include "asset_open.h"
#include "credits_art.h"
#include <stdio.h>
#include <string.h>
#include <malloc.h>
#include "menu_buffers.h"
#include "dce_mem.h"
#include "art_stream.h"
#include "vram_copy.h"

typedef art_slot_t slot_t;   /* resident and loading are picture indices */

/* Chunk timing of the picture being read into a slot. */
typedef struct {
    uint32_t chunks;
    uint32_t total_ms;
    uint32_t worst_ms;
} picture_stats_t;

_Static_assert(CREDITS_ART_CHUNK % ART_STREAM_ALIGN == 0, "chunk is whole DMA units");

static credits_art_t art;
static FILE *file;
static slot_t slot[2];
static picture_stats_t stats[2];   /* by slot */
/* The 64 KB staging chunk a picture is read through on its way to video memory (a PVR store-queue copy needs main RAM as the source): taken in credits_art_open, freed in
 * credits_art_close, NULL outside the roll. It was a static array in .bss (docs/archive/campaign/RAM_DEGRADE_LADDER.md F3). */
static mb_slot_t chunk_slot;
static size_t chunk_freed;   /* what the last close gave back; 0 while a copy keeps it */
static void *alloc32(size_t bytes) { return memalign(32, bytes); }
static uint64_t last_chunk_ms;
static uint32_t all_chunks, all_ms, worst_chunk_ms, pictures_loaded;   /* the roll's summary */

static const char *format_name(unsigned f) { return f == CREDITS_ART_VQ ? "VQ" : "raw 565"; }

unsigned credits_art_open(const char *path, credits_motion_t motion[CREDITS_ART_MAX]) {
    credits_art_close();
    dce_memset(slot, 0, sizeof(slot));
    all_chunks = all_ms = worst_chunk_ms = pictures_loaded = 0;
    last_chunk_ms = 0;
    file = sh4der_asset_fopen(path ? path : "/cd/credits_art.pak", "rb");
    if (!file) return 0;
    uint8_t head[CREDITS_ART_HEADER_BYTES] __attribute__((aligned(32)));   /* 1,296 B on the stack for the one read (was a static) */
    fseek(file, 0, SEEK_END);
    const long size = ftell(file);
    fseek(file, 0, SEEK_SET);
    const size_t got = size > 0 ? fread(head, 1, sizeof(head) < (size_t)size ? sizeof(head) : (size_t)size, file) : 0;
    if (size <= 0 || credits_art_parse(head, got, (size_t)size, &art)) {
        printf("CREDITS ART: %s is not a credits pack\n", path ? path : "/cd/credits_art.pak");
        fclose(file); file = NULL;
        return 0;
    }
    if (!mb_slot_acquire(&chunk_slot, CREDITS_ART_CHUNK, alloc32)) {   /* no main RAM for the chunk: no carousel, the drawn background (as a missing pack) */
        printf("CREDITS ART: no main RAM for the %u KB staging chunk\n", (unsigned)(CREDITS_ART_CHUNK / 1024));
        credits_art_close();
        return 0;
    }
    uint32_t biggest = 0;
    for (unsigned i = 0; i < art.count; i++) if (art.row[i].length > biggest) biggest = art.row[i].length;
    for (int s = 0; s < 2; s++) {
        slot[s].memory = pvr_mem_malloc(biggest);
        slot[s].resident = slot[s].loading = -1;
        if (!slot[s].memory) {   /* video memory is short: no carousel */
            printf("CREDITS ART: no video memory for %u bytes\n", (unsigned)biggest);
            credits_art_close();
            return 0;
        }
    }
    for (unsigned i = 0; i < art.count; i++) {
        dce_memcpy(motion[i].start, art.row[i].start, sizeof(motion[i].start));
        dce_memcpy(motion[i].end, art.row[i].end, sizeof(motion[i].end));
    }
    printf("CREDITS ART: %u pictures, 2 slots of %u KB\n", art.count, (unsigned)(biggest / 1024));
    return art.count;
}

static art_source_t chunk_source(void) {
    const art_source_t src = {
        .file = file,
        .chunk = chunk_slot.p,
        .bytes = CREDITS_ART_CHUNK
    };
    return src;
}

/* The picture is resident: counted and logged. */
static void finish(unsigned index) {
    const credits_art_row_t *row = &art.row[index];
    const picture_stats_t *p = &stats[index & 1];
    pictures_loaded++;
    printf("CREDITS ART: picture %u %s (%s) %u chunks, %u ms, worst chunk %u ms\n", index,
           row->name, format_name(row->format), (unsigned)p->chunks, (unsigned)p->total_ms,
           (unsigned)p->worst_ms);
}

static void read_failed(slot_t *s) {
    printf("CREDITS ART: read failed in picture %d at %u\n", s->loading, (unsigned)s->done);
    art_slot_drop(s);
}

/* A chunk read that began at t0 ms: the picture's and the roll's timing. */
static void count_chunk(picture_stats_t *p, uint64_t t0) {
    const uint64_t t1 = timer_ms_gettime64();
    const uint32_t ms = (uint32_t)(t1 - t0);
    last_chunk_ms = t1;
    p->chunks++;
    p->total_ms += ms;
    if (ms > p->worst_ms)
        p->worst_ms = ms;
    all_chunks++;
    all_ms += ms;
    if (ms > worst_chunk_ms)
        worst_chunk_ms = ms;
}

/* What one step of picture `index` gave (art_stream.h), begun at t0 ms. */
static void step_result(slot_t *s, unsigned index, int got, uint64_t t0) {
    switch (got) {
    case ART_READ:
        count_chunk(&stats[index & 1], t0);
        break;
    case ART_DONE:
        finish(index);
        break;
    case ART_FAIL:
        read_failed(s);
        break;
    default:
        break;
    }
}

static void begin(unsigned index) {
    picture_stats_t *p = &stats[index & 1];
    art_slot_begin(&slot[index & 1], (int)index);   /* the old picture is gone at once */
    p->chunks = 0;
    p->total_ms = 0;
    p->worst_ms = 0;
}

/* One step of picture `index` in the roll's frame. `next`: the picture after the one on the
   screen, whose next chunk is read only CREDITS_ART_CHUNK_GAP ms after the last one. */
static void pump_picture(slot_t *s, unsigned index, int next) {
    const credits_art_row_t *row = &art.row[index];
    const uint64_t now = timer_ms_gettime64();
    if (next && now - last_chunk_ms < CREDITS_ART_CHUNK_GAP) {
        step_result(s, index, art_slot_settle(s, row), now);
        return;
    }
    const art_source_t src = chunk_source();
    step_result(s, index, art_slot_step(s, row, &src), now);
}

int credits_art_load_now(unsigned index) {
    if (!file || index >= art.count) return -1;
    slot_t *s = &slot[index & 1];
    if (s->resident == (int)index) return 0;
    begin(index);
    const credits_art_row_t *row = &art.row[index];
    const art_source_t src = chunk_source();
    while (s->loading == (int)index) {
        const uint64_t t0 = timer_ms_gettime64();
        step_result(s, index, art_slot_chunk_now(s, row, &src), t0);
    }
    return s->resident == (int)index ? 0 : -1;
}

void credits_art_pump(unsigned current) {
    if (!file) return;
    for (unsigned want = current; want <= current + 1 && want < art.count; want++) {
        slot_t *s = &slot[want & 1];
        if (s->resident == (int)want) continue;
        if (s->loading != (int)want) {
            if (s->loading >= 0) continue;   /* the slot is still being filled with another picture */
            if (want == current + 1 && s->resident == (int)current) continue;   /* cannot happen (the slots alternate); never evict the picture on the screen */
            begin(want);
        }
        pump_picture(s, want, want == current + 1);
        return;   /* one chunk a frame, the picture on the screen first */
    }
}

const pvr_poly_hdr_t *credits_art_header(unsigned index) {
    if (!file || index >= art.count || slot[index & 1].resident != (int)index) return NULL;
    return &slot[index & 1].header;
}

void credits_art_close(void) {
    if (file) {
        printf("CREDITS ART: %u pictures read, %u chunks, %u ms in all, worst chunk %u ms\n", (unsigned)pictures_loaded, (unsigned)all_chunks, (unsigned)all_ms, (unsigned)worst_chunk_ms);
        fclose(file);
        file = NULL;
    }
    for (int s = 0; s < 2; s++) {
        art_slot_cancel(&slot[s]);   /* the DMA stops before its block and buffer are freed */
        if (slot[s].memory)
            pvr_mem_free(slot[s].memory);
        art_slot_clear(&slot[s]);
    }
    chunk_freed = chunk_slot.p && vram_free(chunk_slot.p) ? chunk_slot.bytes : 0;
    chunk_slot.p = NULL;
    mb_slot_release(&chunk_slot);   /* clears the slot's size */
}

/* The chunk's bytes back to the heap (and the file and video slots closed with it): what release_menu_buffers counts. Idempotent. */
size_t credits_art_release(void) {
    credits_art_close();
    return chunk_freed;
}
