/* Full-screen pictures streamed from a pack on disc into a block of video memory, one chunk
   at a time through a RAM buffer, by PVR DMA (vram_copy.h). The credits carousel and the
   OUTPOST story pictures share it.
   One chunk is in flight in the whole game: art_slot_step reads the next chunk only after
   the copy of the last one has ended, so a buffer is never rewritten while the DMA reads it.
   A slot is drawn only once resident: its header is made after its last chunk has landed.
   art_slot_cancel runs before a slot's block is freed, art_chunk_cancel before a buffer is. */
#ifndef ART_STREAM_H
#define ART_STREAM_H
#include <stdint.h>
#include <stdio.h>
#include <dc/pvr.h>
#include "credits_art.h"

#define ART_STREAM_ALIGN 32u   /* buffer alignment and chunk length unit of the PVR DMA */

enum {
    ART_WAIT = 0,   /* nothing read this call: a copy is running or the channel is taken */
    ART_READ = 1,   /* a chunk was read; its copy started or starts on a later call */
    ART_DONE = 2,   /* the whole picture is in video memory and its header is made */
    ART_FAIL = 3    /* a read or a copy failed: the caller logs it, then art_slot_drop */
};

typedef struct {
    pvr_ptr_t memory;        /* the video memory block */
    uint32_t bytes;          /* its size, where the owner tracks it */
    int resident;            /* the pack row held, -1 none */
    int loading;             /* the pack row being read into it, -1 none */
    uint32_t done;           /* bytes of it in video memory */
    pvr_poly_hdr_t header;   /* valid only while resident */
} art_slot_t;

/* Where chunks come from: the open pack and a RAM buffer of `bytes`, 32-byte aligned. */
typedef struct {
    FILE *file;
    uint8_t *chunk;
    uint32_t bytes;
} art_source_t;

/* Empties the slot's fields; its block must already be freed. */
void art_slot_clear(art_slot_t *s);
/* Starts reading pack row `row` into the slot; the old picture is gone from the first byte. */
void art_slot_begin(art_slot_t *s, int row);
/* Drops the picture being read, after a failure. */
void art_slot_drop(art_slot_t *s);
/* Once a frame: ends the slot's last copy, then reads and starts its next chunk. */
int art_slot_step(art_slot_t *s, const credits_art_row_t *row, const art_source_t *src);
/* As art_slot_step, but never reads: only ends the slot's last copy. */
int art_slot_settle(art_slot_t *s, const credits_art_row_t *row);
/* At a load, where no frame is drawn: one chunk read and copied, waiting for the copy.
   ART_READ, ART_DONE (on the call after the last chunk) or ART_FAIL. */
int art_slot_chunk_now(art_slot_t *s, const credits_art_row_t *row, const art_source_t *src);
/* Stops the slot's chunk copy, if it is the one in flight. */
void art_slot_cancel(art_slot_t *s);
/* Stops the chunk copy that reads from `chunk`, if there is one. */
void art_chunk_cancel(const uint8_t *chunk);
#endif
