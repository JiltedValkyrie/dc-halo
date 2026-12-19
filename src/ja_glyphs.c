#include "ja_glyphs.h"
#include "dce_mem.h"

unsigned ja_glyph_id(unsigned char lead, unsigned char trail) { return ((unsigned)(lead & 0x7Fu) << 7) | (trail & 0x7Fu); }
int ja_is_pair(const char *p) { return (unsigned char)p[0] >= 0x80 && (unsigned char)p[1] >= 0x80; }

#ifdef _arch_dreamcast
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <kos.h>
#include <kos/mm.h>
#include <malloc.h>
#include <sh4zam/shz_sh4zam.h>
#include <ksma_twiddle.h>
#include "glyph_pool.h"
#include "vram_copy.h"
#include "discio_route.h"   /* last: fopen / fread read the disc through discio, as subtitles.c */

#define JG_PAL_BANK 29   /* hud.c HUD_PAL_BANK: entry n white at alpha n * 17, the glyph's coverage (convert_fonts.py packed 2) */

static uint8_t *file;
static unsigned count;
static size_t file_bytes;
static pvr_ptr_t tex;

/* A slot's texels: READY in video memory, DIRTY only in RAM, COPYING on their way. */
enum {
    SLOT_READY = 0,
    SLOT_DIRTY,
    SLOT_COPYING
};

/* The slot headers, the slots' texels as video memory holds them, and the pool's bookkeeping
   (15.9 KB): made at open, freed at close, so a language without ja gameplay text holds none
   of it. Headers first and texels next: both 32-byte aligned for the copy to video memory. */
static struct {
    pvr_poly_hdr_t hdr[GLYPH_POOL_SLOTS];
    uint8_t texels[GLYPH_POOL_BYTES];
    uint8_t state[GLYPH_POOL_SLOTS];
    glyph_pool_t pool;
} *st;
_Static_assert(offsetof(__typeof__(*st), state) % 8u == 0, "shz_memset8 clears state");
_Static_assert(sizeof(st->state) % 8u == 0, "shz_memset8 clears state");
static vram_job_t copy_job;     /* the one copy of slots to video memory */
static unsigned dirty_first;    /* the slots changed since the last copy: first .. last */
static unsigned dirty_last;
static unsigned copy_first;     /* the slots of the copy on its way: first .. last */
static unsigned copy_last;
static uint32_t late_draws;     /* glyph draws left out while their slot was still copying */

static unsigned rd32(const uint8_t *p) { return p[0] | (unsigned)p[1] << 8 | (unsigned)p[2] << 16 | (unsigned)p[3] << 24; }

static size_t free_ram(void) {   /* = sys_free_ram (level.c): the LOADRAM rows' number */
    struct mallinfo mi = mallinfo();
    uintptr_t heap_end = (uintptr_t)mm_sbrk(0);
    size_t heap_top = _arch_mem_top - THD_KERNEL_STACK_SIZE;
    return mi.fordblks + (heap_end < heap_top ? heap_top - heap_end : 0);
}

static const jg_entry_t *find(unsigned id) {
    const jg_entry_t *e = (const jg_entry_t *)(file + 16);
    unsigned lo = 0, hi = count;
    while (lo < hi) {   /* the file is sorted by id: an integer search, no SH4ZAM equivalent */
        const unsigned mid = lo + (hi - lo) / 2;
        if (e[mid].id < id) lo = mid + 1; else hi = mid;
    }
    return lo < count && e[lo].id == id ? &e[lo] : NULL;
}

int ja_glyphs_ready(void) { return file != NULL; }
size_t ja_glyphs_ram(void) { return file ? file_bytes + sizeof *st : 0; }

unsigned ja_pair_advance(unsigned char lead, unsigned char trail) {
    const jg_entry_t *e = file ? find(ja_glyph_id(lead, trail)) : NULL;
    return e ? e->adv : JG_CELL;
}

static void spans_clear(void) {
    dirty_first = GLYPH_POOL_SLOTS;
    dirty_last = 0;
    copy_first = GLYPH_POOL_SLOTS;
    copy_last = 0;
}

void ja_glyphs_close(void) {
    vram_job_cancel(&copy_job);   /* the DMA stops before its block and source are freed */
    if (late_draws)
        printf("JA GLYPHS: %lu glyph draw(s) waited a frame for their copy\n",
               (unsigned long)late_draws);
    late_draws = 0;
    if (st && st->pool.dropped) printf("JA GLYPHS: %lu glyph draw(s) found no free slot this level (%u slots, %u KB of VRAM)\n", (unsigned long)st->pool.dropped, GLYPH_POOL_SLOTS, (unsigned)(GLYPH_POOL_BYTES / 1024u));   /* once per level: a frame wanted more distinct glyphs than the pool holds */
    free(st);
    st = NULL;
    if (tex) pvr_mem_free(tex);
    tex = NULL;
    free(file);
    file = NULL; count = 0; file_bytes = 0;
}

/* DCJG: "DCJG", u32 count, 8 pad, count x jg_entry_t sorted by id, count x 128 B. */
const char *ja_glyphs_open(const char *path, size_t ram_floor, uint32_t vram_reserve) {
    if (file) return NULL;
    FILE *f = fopen(path, "rb");
    long size = -1;
    if (f && !fseek(f, 0, SEEK_END)) size = ftell(f);
    if (f) rewind(f);
    if (size < 16 || size > (long)(16u + 4096u * (sizeof(jg_entry_t) + JG_BYTES))) { if (f) fclose(f); return "glyph file not on the disc or too big"; }
    if (free_ram() < (size_t)size + sizeof *st + ram_floor) {
        fclose(f);
        return "RAM: the heap would go under its floor (glyph file)";
    }
    uint8_t *data = malloc((size_t)size);
    if (!data || fread(data, 1, (size_t)size, f) != (size_t)size) { free(data); fclose(f); return "glyph file read failed"; }
    fclose(f);
    const unsigned n = rd32(data + 4);
    if (memcmp(data, "DCJG", 4) || !n || n > 4096 || (size_t)size != 16u + (size_t)n * (sizeof(jg_entry_t) + JG_BYTES)) { free(data); return "not a DCJG glyph file"; }
    if (pvr_mem_available() < GLYPH_POOL_BYTES + vram_reserve) { free(data); return "VRAM under the reserve"; }
    tex = pvr_mem_malloc(GLYPH_POOL_BYTES);   /* the one VRAM allocation: GLYPH_POOL_SLOTS x 128 B, never grown */
    if (!tex) { free(data); return "VRAM"; }
    st = memalign(32, sizeof *st);
    if (!st) { pvr_mem_free(tex); tex = NULL; free(data); return "RAM: the slot headers"; }
    for (unsigned i = 0; i < GLYPH_POOL_SLOTS; i++) {
        pvr_poly_cxt_t ctx;
        pvr_poly_cxt_txr(&ctx, PVR_LIST_TR_POLY, PVR_TXRFMT_PAL4BPP | PVR_TXRFMT_4BPP_PAL(JG_PAL_BANK) | PVR_TXRFMT_TWIDDLED, JG_CELL, JG_CELL,
                         (pvr_ptr_t)((uintptr_t)tex + i * JG_BYTES), PVR_FILTER_BILINEAR);
        ctx.gen.culling = PVR_CULLING_NONE;
        ctx.depth.comparison = PVR_DEPTHCMP_ALWAYS;
        ctx.depth.write = PVR_DEPTHWRITE_DISABLE;
        pvr_poly_compile(&st->hdr[i], &ctx);
    }
    file = data; count = n; file_bytes = (size_t)size;
    shz_memset8(st->state, SLOT_READY, sizeof st->state);
    glyph_pool_reset(&st->pool);
    spans_clear();
    return NULL;
}

static void slot_dirty_span(unsigned slot) {
    if (slot < dirty_first)
        dirty_first = slot;
    if (slot > dirty_last)
        dirty_last = slot;
}

/* The copy on its way has ended (its slots READY) or stopped (DIRTY again, copied next frame).
   A slot written again while it was copying stays DIRTY. */
static void slots_settle(void) {
    const int state = vram_job_poll(&copy_job);
    if (state == VRAM_JOB_IDLE || state == VRAM_JOB_RUNNING)
        return;
    uint8_t after = SLOT_DIRTY;
    if (state == VRAM_JOB_DONE)
        after = SLOT_READY;
    for (unsigned i = copy_first; i <= copy_last && i < GLYPH_POOL_SLOTS; i++) {
        if (st->state[i] == SLOT_COPYING)
            st->state[i] = after;
        if (after == SLOT_DIRTY && st->state[i] == SLOT_DIRTY)
            slot_dirty_span(i);
    }
    copy_first = GLYPH_POOL_SLOTS;
    copy_last = 0;
    vram_job_cancel(&copy_job);   /* not on the channel: back to IDLE */
}

/* The changed slots, first to last, in one background copy. At a frame start only: the render
   of the frame before last has ended, and a slot changed then was not drawn since. */
static void slots_copy(void) {
    if (dirty_first > dirty_last || copy_first <= copy_last)
        return;
    const uint32_t offset = dirty_first * JG_BYTES;
    const uint32_t bytes = (dirty_last - dirty_first + 1u) * JG_BYTES;
    const pvr_ptr_t to = (pvr_ptr_t)((uintptr_t)tex + offset);
    if (vram_job_start(&copy_job, to, st->texels + offset, bytes, NULL) != VRAM_COPY_RUNNING)
        return;   /* the channel is taken: the next frame tries again */
    for (unsigned i = dirty_first; i <= dirty_last; i++) {
        if (st->state[i] == SLOT_DIRTY)
            st->state[i] = SLOT_COPYING;
    }
    copy_first = dirty_first;
    copy_last = dirty_last;
    dirty_first = GLYPH_POOL_SLOTS;
    dirty_last = 0;
}

/* F-LANG-JA: the pool's line is one frame, not a timer bucket: the frame-begin hooks (after pvr_scene_begin) call this once, and every draw of the frame shares the line */
void ja_glyphs_frame(void) {
    if (!file) return;
    glyph_pool_line(&st->pool);
    slots_settle();
    slots_copy();
}

/* A slot takes its new glyph in RAM, twiddled as video memory wants it. */
static void slot_fill(unsigned slot, const jg_entry_t *e) {
    const jg_entry_t *rows = (const jg_entry_t *)(file + 16);
    const size_t bits_at = 16u + (size_t)count * sizeof(jg_entry_t);
    const uint8_t *bits = file + bits_at + (size_t)(e - rows) * JG_BYTES;
    ksma_twiddle_4bpp(st->texels + slot * JG_BYTES, bits, JG_CELL, JG_CELL);
    st->state[slot] = SLOT_DIRTY;
    slot_dirty_span(slot);
}

const jg_entry_t *ja_glyph_use(unsigned id, const void **header) {
    if (!file) return NULL;
    const jg_entry_t *e = find(id);
    if (!e) return NULL;
    int fresh;
    const int slot = glyph_pool_get(&st->pool, e->id, &fresh);
    if (slot < 0) return NULL;
    if (fresh)
        slot_fill((unsigned)slot, e);
    if (st->state[slot] == SLOT_COPYING)
        slots_settle();   /* a copy of a few slots often ends within the frame */
    if (st->state[slot] != SLOT_READY) {
        if (late_draws < UINT32_MAX)
            late_draws++;
        return NULL;   /* drawn from the frame its copy has ended */
    }
    *header = &st->hdr[slot];
    return e;
}
#endif
