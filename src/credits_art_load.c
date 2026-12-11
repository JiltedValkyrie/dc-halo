#include "credits_art_load.h"
#include "credits_art.h"
#include <stdio.h>
#include <string.h>
#include <malloc.h>
#include "menu_buffers.h"
#include "dce_mem.h"

typedef struct {
    pvr_ptr_t memory;
    int resident;              /* the picture held, or -1 */
    int loading;               /* the picture being read into it, or -1 */
    uint32_t done;             /* bytes of it read so far */
    uint32_t chunks, total_ms, worst_ms;   /* of the picture being read */
    pvr_poly_hdr_t header;
} slot_t;

static credits_art_t art;
static FILE *file;
static slot_t slot[2];
/* The 64 KB staging chunk a picture is read through on its way to video memory (a PVR store-queue copy needs main RAM as the source): taken in credits_art_open, freed in
 * credits_art_close, NULL outside the roll. It was a static array in .bss (docs/archive/campaign/RAM_DEGRADE_LADDER.md F3). */
static mb_slot_t chunk_slot;
static void *alloc32(size_t bytes) { return memalign(32, bytes); }
static uint64_t last_chunk_ms;
static uint32_t all_chunks, all_ms, worst_chunk_ms, pictures_loaded;   /* the roll's summary */

static const char *format_name(unsigned f) { return f == CREDITS_ART_VQ ? "VQ" : "raw 565"; }

unsigned credits_art_open(const char *path, credits_motion_t motion[CREDITS_ART_MAX]) {
    credits_art_close();
    dce_memset(slot, 0, sizeof(slot));
    all_chunks = all_ms = worst_chunk_ms = pictures_loaded = 0;
    last_chunk_ms = 0;
    file = fopen(path ? path : "/cd/credits_art.pak", "rb");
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

static void finish(slot_t *s, unsigned index) {
    const credits_art_row_t *row = &art.row[index];
    pvr_poly_cxt_t cxt;
    const uint32_t format = PVR_TXRFMT_RGB565 | PVR_TXRFMT_TWIDDLED | (row->format == CREDITS_ART_VQ ? PVR_TXRFMT_VQ_ENABLE : 0);
    pvr_poly_cxt_txr(&cxt, PVR_LIST_TR_POLY, format, row->width, row->height, s->memory, PVR_FILTER_BILINEAR);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&s->header, &cxt);
    s->resident = (int)index;
    s->loading = -1;
    pictures_loaded++;
    printf("CREDITS ART: picture %u %s (%s) %u chunks, %u ms, worst chunk %u ms\n", index, row->name, format_name(row->format), (unsigned)s->chunks, (unsigned)s->total_ms, (unsigned)s->worst_ms);
}

/* one chunk of the picture being read into `s`; 1 when it is complete */
static int read_chunk(slot_t *s) {
    const credits_art_row_t *row = &art.row[s->loading];
    uint32_t n = row->length - s->done;
    if (n > CREDITS_ART_CHUNK) n = CREDITS_ART_CHUNK;
    uint8_t *chunk = chunk_slot.p;
    const uint64_t t0 = timer_ms_gettime64();
    if (!chunk || fseek(file, (long)(row->offset + s->done), SEEK_SET) || fread(chunk, 1, n, file) != n) {
        printf("CREDITS ART: read failed in picture %d at %u\n", s->loading, (unsigned)s->done);
        s->loading = -1; s->done = 0;
        return 0;
    }
    pvr_txr_load(chunk, (char *)s->memory + s->done, n);
    const uint32_t ms = (uint32_t)(timer_ms_gettime64() - t0);
    last_chunk_ms = t0 + ms;
    s->done += n; s->chunks++; s->total_ms += ms;
    if (ms > s->worst_ms) s->worst_ms = ms;
    all_chunks++; all_ms += ms;
    if (ms > worst_chunk_ms) worst_chunk_ms = ms;
    return s->done >= row->length;
}

static void begin(unsigned index) {
    slot_t *s = &slot[index & 1];
    s->resident = -1;   /* the slot's old picture is gone from the first byte */
    s->loading = (int)index; s->done = 0; s->chunks = s->total_ms = s->worst_ms = 0;
}

int credits_art_load_now(unsigned index) {
    if (!file || index >= art.count) return -1;
    slot_t *s = &slot[index & 1];
    if (s->resident == (int)index) return 0;
    begin(index);
    while (s->loading == (int)index)
        if (read_chunk(s)) finish(s, index);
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
        const uint64_t now = timer_ms_gettime64();
        if (want == current + 1 && now - last_chunk_ms < CREDITS_ART_CHUNK_GAP) return;   /* the next picture: not before the gap since the last chunk */
        if (read_chunk(s)) finish(s, want);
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
        if (slot[s].memory) pvr_mem_free(slot[s].memory);
        slot[s].memory = NULL;
        slot[s].resident = slot[s].loading = -1;
    }
    mb_slot_release(&chunk_slot);
}

/* The chunk's bytes back to the heap (and the file and video slots closed with it): what release_menu_buffers counts. Idempotent. */
size_t credits_art_release(void) {
    const size_t held = chunk_slot.p ? chunk_slot.bytes : 0;
    credits_art_close();
    return held;
}
