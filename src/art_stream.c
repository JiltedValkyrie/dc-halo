/* Pictures streamed from disc to video memory one chunk at a time (art_stream.h). */
#include "art_stream.h"
#include "dce_mem.h"
#include "vram_copy.h"

/* The one chunk in flight: its slot, its buffer and its length. */
static struct {
    vram_job_t job;
    art_slot_t *owner;      /* NULL: no chunk in flight */
    const uint8_t *chunk;
    uint32_t bytes;
} flight;

/* The buffer is free again; a running copy is stopped first. */
static void flight_clear(void) {
    vram_job_cancel(&flight.job);
    flight.owner = NULL;
    flight.chunk = NULL;
    flight.bytes = 0;
}

/* Another slot's chunk leaves the buffer: landed bytes count into that slot, a chunk that
   failed or never started is read again on that slot's turn. 0 while its copy runs. */
static int flight_yield(void) {
    const int state = vram_job_poll(&flight.job);
    if (state == VRAM_JOB_RUNNING)
        return 0;
    if (state == VRAM_JOB_DONE)
        flight.owner->done += flight.bytes;
    flight_clear();
    return 1;
}

/* At a load: the chunk in flight, if any, ends (a stuck copy is stopped by the pump). */
static void flight_wait(void) {
    while (flight.owner && !flight_yield())
        ;
}

static pvr_ptr_t slot_target(const art_slot_t *s) {
    return (pvr_ptr_t)((uint8_t *)s->memory + s->done);
}

/* Starts the copy of the chunk in flight: ART_WAIT when it runs or the channel is taken
   (the chunk is kept), ART_FAIL when the DMA refuses it (the buffer is freed). */
static int flight_start(void) {
    const int got = vram_job_start(&flight.job, slot_target(flight.owner), flight.chunk,
                                   flight.bytes, NULL);
    if (got != VRAM_COPY_FAILED)
        return ART_WAIT;
    flight_clear();
    return ART_FAIL;
}

static uint32_t texture_format(const credits_art_row_t *row) {
    uint32_t format = PVR_TXRFMT_RGB565 | PVR_TXRFMT_TWIDDLED;
    if (row->format == CREDITS_ART_VQ)
        format |= PVR_TXRFMT_VQ_ENABLE;
    return format;
}

/* The whole picture has landed: its header is made and it becomes resident. */
static void slot_finish(art_slot_t *s, const credits_art_row_t *row) {
    pvr_poly_cxt_t cxt;
    pvr_poly_cxt_txr(&cxt, PVR_LIST_TR_POLY, texture_format(row), row->width, row->height,
                     s->memory, PVR_FILTER_BILINEAR);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&s->header, &cxt);
    s->resident = s->loading;
    s->loading = -1;
}

/* The length of the slot's next chunk: the buffer's size or what is left of the picture. */
static uint32_t chunk_length(const art_slot_t *s, const credits_art_row_t *row,
                             const art_source_t *src) {
    const uint32_t left = row->length - s->done;
    if (left < src->bytes)
        return left;
    return src->bytes;
}

/* Reads the slot's next `n` bytes into the buffer; -1 on a failed read. */
static int chunk_read(const art_slot_t *s, const credits_art_row_t *row,
                      const art_source_t *src, uint32_t n) {
    if (!src->file || !src->chunk)
        return -1;
    if (fseek(src->file, (long)(row->offset + s->done), SEEK_SET))
        return -1;
    if (fread(src->chunk, 1, n, src->file) != n)
        return -1;
    return 0;
}

void art_slot_clear(art_slot_t *s) {
    art_slot_cancel(s);
    s->memory = NULL;
    s->bytes = 0;
    s->resident = -1;
    s->loading = -1;
    s->done = 0;
}

void art_slot_begin(art_slot_t *s, int row) {
    art_slot_cancel(s);
    s->resident = -1;
    s->loading = row;
    s->done = 0;
}

void art_slot_drop(art_slot_t *s) {
    art_slot_cancel(s);
    s->loading = -1;
    s->done = 0;
}

int art_slot_settle(art_slot_t *s, const credits_art_row_t *row) {
    if (s->loading < 0)
        return ART_WAIT;
    if (flight.owner == s) {
        const int state = vram_job_poll(&flight.job);
        if (state == VRAM_JOB_FAILED) {
            flight_clear();
            return ART_FAIL;
        }
        if (state != VRAM_JOB_DONE)
            return ART_WAIT;
        s->done += flight.bytes;
        flight_clear();
    }
    if (s->done < row->length)
        return ART_WAIT;
    slot_finish(s, row);
    return ART_DONE;
}

int art_slot_step(art_slot_t *s, const credits_art_row_t *row, const art_source_t *src) {
    const int settled = art_slot_settle(s, row);
    if (settled != ART_WAIT || s->loading < 0)
        return settled;
    if (flight.owner == s)
        return flight_start();   /* running: BUSY, nothing changes; kept: a retry */
    if (flight.owner && !flight_yield())
        return ART_WAIT;
    const uint32_t n = chunk_length(s, row, src);
    if (chunk_read(s, row, src, n))
        return ART_FAIL;
    flight.owner = s;
    flight.chunk = src->chunk;
    flight.bytes = n;
    if (flight_start() == ART_FAIL)
        return ART_FAIL;
    return ART_READ;
}

int art_slot_chunk_now(art_slot_t *s, const credits_art_row_t *row, const art_source_t *src) {
    flight_wait();
    if (s->done >= row->length) {
        slot_finish(s, row);
        return ART_DONE;
    }
    const uint32_t n = chunk_length(s, row, src);
    if (chunk_read(s, row, src, n))
        return ART_FAIL;
    if (vram_copy(slot_target(s), src->chunk, n) != VRAM_COPY_DONE)
        return ART_FAIL;
    s->done += n;
    return ART_READ;
}

void art_slot_cancel(art_slot_t *s) {
    if (flight.owner == s)
        flight_clear();
}

void art_chunk_cancel(const uint8_t *chunk) {
    if (chunk && flight.chunk == chunk)
        flight_clear();
}
