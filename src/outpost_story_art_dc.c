/* OUTPOST story pictures on the Dreamcast (src/outpost_story_art.h; Halo: DCE DEPARTURE, not OpenCE). The pack is read in 16 KB chunks through one staging buffer
 * (a store-queue copy to video memory needs main RAM as its source, as credits_art_load.c), one chunk a frame once a page runs, so no frame waits for the disc.
 * Video memory: the reader and the opening (level_pvr_start's full pool, the HUD font only) take two 67.6 KB slots while the page is open (the picture on screen
 * and the next one, for a crossfade); the BRIEFING page takes one slot, and only while the menu's pool keeps OSA_MENU_SPARE free after it. Everything is freed
 * when the page closes; a missing pack, a document without pictures or a refused allocation leaves the page as it was. */
#include <kos.h>
#include "asset_open.h"
#include <malloc.h>
#include <stdio.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "hud.h"
#include "outpost_story_art.h"
#include "dce_mem.h"
#include "art_stream.h"
#include "vram_copy.h"

#define OSA_CHUNK (16u * 1024u)

_Static_assert(OSA_CHUNK % ART_STREAM_ALIGN == 0, "chunk is whole DMA units");

typedef art_slot_t slot_t;   /* resident and loading are pack rows */

static osa_pack_t pack;
static FILE *file;
static uint8_t *chunk;   /* OSA_CHUNK, memalign 32: only while a picture is being read */
static int pack_open(void) {
    if (file) return 1;
    file = sh4der_asset_fopen(OSA_PATH, "rb");
    if (!file) return 0;
    static uint8_t head[OSA_HEADER_BYTES] __attribute__((aligned(32)));
    fseek(file, 0, SEEK_END);
    const long size = ftell(file);
    fseek(file, 0, SEEK_SET);
    const size_t got = size > 0 ? fread(head, 1, sizeof(head) < (size_t)size ? sizeof(head) : (size_t)size, file) : 0;
    if (size <= 0 || osa_parse(head, got, (size_t)size, &pack)) {
        printf("STORY ART: %s is not a story art pack\n", OSA_PATH);
        fclose(file); file = NULL;
        return 0;
    }
    return 1;
}
static void pack_close(void) {
    if (file) fclose(file);
    file = NULL;
    art_chunk_cancel(chunk);   /* the DMA stops before its source is freed */
    vram_free(chunk);
    chunk = NULL;
}

static void slot_free(slot_t *s) {
    art_slot_cancel(s);   /* the DMA stops before its block is freed */
    if (s->memory)
        pvr_mem_free(s->memory);
    art_slot_clear(s);
}
static int slot_alloc(slot_t *s, uint32_t bytes, uint32_t spare) {
    if (s->memory && s->bytes >= bytes) return 1;
    slot_free(s);
    if (pvr_mem_available() < bytes + spare) { printf("STORY ART: %u KB of video memory free, %u KB needed: no picture\n", (unsigned)(pvr_mem_available() / 1024), (unsigned)((bytes + spare) / 1024)); return 0; }
    s->memory = pvr_mem_malloc(bytes);
    if (!s->memory) return 0;
    s->bytes = bytes;
    return 1;
}
static void slot_begin(slot_t *s, int row) {
    art_slot_begin(s, row);
}

/* The pack and the staging chunk, taken on the first read; 0 when there is no RAM for it. */
static int slot_source(art_source_t *src) {
    if (!chunk)
        chunk = memalign(ART_STREAM_ALIGN, OSA_CHUNK);
    src->file = file;
    src->chunk = chunk;
    src->bytes = OSA_CHUNK;
    return chunk != NULL;
}

/* What one step of the slot's picture gave (art_stream.h); 1 when it is complete. */
static int slot_result(slot_t *s, const credits_art_row_t *row, int got) {
    if (got == ART_FAIL) {
        printf("STORY ART: read failed in %s at %u\n", row->name, (unsigned)s->done);
        art_slot_drop(s);
        return 0;
    }
    if (got != ART_DONE)
        return 0;
    printf("STORY ART: %s in video memory (%u KB)\n", row->name, (unsigned)(row->length / 1024));
    return 1;
}

/* One step of the slot's picture, in a frame; 1 when it is complete (the header is made). */
static int slot_pump(slot_t *s) {
    if (s->loading < 0 || !file)
        return 0;
    art_source_t src;
    if (!slot_source(&src)) {
        s->loading = -1;
        return 0;
    }
    const credits_art_row_t *row = &pack.row[s->loading];
    return slot_result(s, row, art_slot_step(s, row, &src));
}

/* The slot's whole picture now, waiting for each copy: only where no frame is drawn. */
static void slot_load_now(slot_t *s) {
    art_source_t src;
    if (!slot_source(&src)) {
        s->loading = -1;
        return;
    }
    while (s->loading >= 0 && file) {
        const credits_art_row_t *row = &pack.row[s->loading];
        slot_result(s, row, art_slot_chunk_now(s, row, &src));
    }
}

/* a picture over the whole 640 x 480 layout: x0 .. x1 in screen pixels, the window as its texture coordinates, argb its colour (alpha = opacity) */
static void picture_quad(const pvr_poly_hdr_t *header, float x0, float x1, float yscale, const float uv[4], uint32_t argb, float z) {
    pvr_prim((void *)header, sizeof(*header));
    const float x[4] = { x0, x1, x0, x1 }, y[4] = { 0.0f, 0.0f, 480.0f * yscale, 480.0f * yscale };
    const float u[4] = { uv[0], uv[2], uv[0], uv[2] }, v[4] = { uv[1], uv[1], uv[3], uv[3] };
    pvr_vertex_t vertex;
    dce_memset(&vertex, 0, sizeof(vertex));
    for (int i = 0; i < 4; i++) {
        vertex.flags = i == 3 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        vertex.x = x[i]; vertex.y = y[i]; vertex.z = z;
        vertex.u = u[i]; vertex.v = v[i]; vertex.argb = argb;
        pvr_prim(&vertex, sizeof(vertex));
    }
}
static uint32_t colour(float alpha) {
    const uint32_t a = (uint32_t)(shz_clampf(alpha, 0.0f, 1.0f) * 255.0f + 0.5f), c = (uint32_t)(OSA_DIM * 255.0f + 0.5f);
    return a << 24 | c << 16 | c << 8 | c;
}

/* ---- the reader and the opening ---- */
static struct {
    int on;
    unsigned count;                 /* pictures of the document */
    int row[OSA_PICS];              /* their pack rows (-1 not in the pack) */
    unsigned anchor[OSA_PICS];
    uint32_t avail;
    int cur, prev;                  /* pictures (0..count-1) on screen: cur over prev while it fades in; -1 none */
    float t_cur, t_prev, fade;      /* seconds since each came up; cur's fade-in 0..1 */
    slot_t slot[2];
} page;
static unsigned selected_doc = ~0u;

static slot_t *slot_of(int pic) {
    if (pic < 0 || page.row[pic] < 0) return NULL;
    for (int i = 0; i < 2; i++) if (page.slot[i].resident == page.row[pic]) return &page.slot[i];
    return NULL;
}
static slot_t *slot_loading(int pic) {
    if (pic < 0 || page.row[pic] < 0) return NULL;
    for (int i = 0; i < 2; i++) if (page.slot[i].loading == page.row[pic]) return &page.slot[i];
    return NULL;
}
/* the slot a new picture may take: never the one on screen */
static slot_t *slot_spare(void) {
    slot_t *c = slot_of(page.cur);
    return c == &page.slot[0] ? &page.slot[1] : &page.slot[0];
}

void osa_select_doc(unsigned doc) { selected_doc = doc; }
unsigned osa_take_doc(void) { const unsigned d = selected_doc; selected_doc = ~0u; return d; }

int osa_page_open(unsigned doc, const oi_doc_t *d, float scroll) {
    osa_page_close();
    char codes[OSA_PICS][OSA_CODE];
    const unsigned n = osa_doc_codes(doc, codes);
    if (!n || !d || !pack_open()) { pack_close(); return 0; }
    dce_memset(&page, 0, sizeof(page));
    page.count = osa_doc_anchors(d, doc, page.anchor);
    for (unsigned k = 0; k < n; k++) {
        page.row[k] = osa_find(&pack, codes[k]);
        if (page.row[k] >= 0) page.avail |= 1u << k;
    }
    page.cur = page.prev = -1;
    page.slot[0].resident = page.slot[0].loading = page.slot[1].resident = page.slot[1].loading = -1;
    if (!page.avail) { pack_close(); return 0; }
    uint32_t biggest = 0;
    for (unsigned k = 0; k < n; k++) if (page.row[k] >= 0 && pack.row[page.row[k]].length > biggest) biggest = pack.row[page.row[k]].length;
    const int slots = __builtin_popcount(page.avail) > 1 ? 2 : 1;
    for (int i = 0; i < slots; i++) if (!slot_alloc(&page.slot[i], biggest, 0)) { osa_page_close(); return 0; }
    page.on = 1;
    {   /* the picture the page opens on is read now, before its first frame (one 67.6 KB read): it fades in with the page, never pops in */
        const int want = osa_pick(page.anchor, page.count, page.avail, scroll);
        slot_begin(&page.slot[0], page.row[want]);
        slot_load_now(&page.slot[0]);
        if (slot_of(want)) { page.cur = want; page.fade = 1.0f; }
    }
    printf("STORY ART: document %u, %d of %u pictures in the pack, %d slot(s) of %u KB\n", doc, __builtin_popcount(page.avail), n, slots, (unsigned)(biggest / 1024));
    return 1;
}

void osa_page_frame(float scroll, float dt) {
    if (!page.on) return;
    page.t_cur += dt; page.t_prev += dt;
    if (page.prev >= 0) {
        page.fade += dt * (1.0f / OSA_FADE_S);
        if (page.fade >= 1.0f) { page.fade = 1.0f; page.prev = -1; }
    }
    const int want = osa_pick(page.anchor, page.count, page.avail, scroll);
    if (want >= 0 && want != page.cur) {
        if (slot_of(want)) {   /* resident: it comes up now, over the old one */
            const int first = page.cur < 0;
            page.prev = first ? -1 : page.cur; page.t_prev = page.t_cur;
            page.cur = want; page.t_cur = 0.0f;
            page.fade = first ? 1.0f : 0.0f;   /* the first picture rides the page's own fade */
        } else if (!slot_loading(want)) {
            slot_t *s = slot_spare();
            if (page.prev >= 0 && s == slot_of(page.prev)) page.prev = -1;   /* the picture fading out gives up its slot */
            if (s->memory) slot_begin(s, page.row[want]);
        }
    } else if (want >= 0 && page.prev < 0) {   /* settled: the next picture of the document into the spare slot, so its turn needs no wait */
        for (unsigned k = (unsigned)want + 1u; k < page.count; k++) {
            if (!(page.avail >> k & 1u)) continue;
            slot_t *s = slot_spare();
            if (s->memory && !slot_of((int)k) && !slot_loading((int)k) && s->loading < 0) slot_begin(s, page.row[k]);
            break;
        }
    }
    for (int i = 0; i < 2; i++) if (page.slot[i].loading >= 0) { slot_pump(&page.slot[i]); break; }   /* one chunk a frame */
}

static void page_picture(int pic, float t, float alpha) {
    slot_t *s = slot_of(pic);
    if (!s || alpha <= 0.0f) return;
    const credits_art_row_t *row = &pack.row[page.row[pic]];
    float uv[4];
    osa_window(row->start, row->end, t, uv);
    const float edge = hud_scale_x > 0.0f ? hud_off / hud_scale_x : 0.0f;   /* 768 x 480: out to both sides of the frame */
    picture_quad(&s->header, -edge * hud_scale_x + hud_off, (640.0f + edge) * hud_scale_x + hud_off, hud_scale, uv, colour(alpha), 1400.0f);
}

void osa_page_draw(float alpha) {
    if (!page.on || page.cur < 0) return;
    if (page.prev >= 0) page_picture(page.prev, page.t_prev, alpha);
    page_picture(page.cur, page.t_cur, alpha * shz_smoothstepf(page.fade, 0.0f, 1.0f));
}

void osa_page_close(void) {
    for (int i = 0; i < 2; i++) slot_free(&page.slot[i]);
    dce_memset(&page, 0, sizeof(page));
    page.cur = page.prev = -1;
    page.slot[0].resident = page.slot[0].loading = page.slot[1].resident = page.slot[1].loading = -1;
    pack_close();
}

/* ---- the BRIEFING page (the menu) ---- */
static struct {
    unsigned contract;     /* the contract asked for, 0 none */
    slot_t slot;
    uint64_t since;        /* ms when the picture became resident */
} menu = { .slot = { .resident = -1, .loading = -1 } };

void osa_menu_release(void) {
    slot_free(&menu.slot);
    menu.contract = 0;
    if (!page.on) pack_close();
}

void osa_menu_want(unsigned contract) {
    if (contract != menu.contract) {
        osa_menu_release();
        menu.contract = contract;
        if (!contract) return;
        char code[OSA_CODE];
        osa_contract_code(contract, code);
        const int row = pack_open() ? osa_find(&pack, code) : -1;
        if (row < 0 || !slot_alloc(&menu.slot, pack.row[row].length, OSA_MENU_SPARE)) { pack_close(); return; }
        slot_begin(&menu.slot, row);
    }
    if (menu.slot.loading >= 0 && slot_pump(&menu.slot)) {
        menu.since = timer_ms_gettime64();
        if (!page.on) pack_close();   /* the file and the staging chunk are not kept on a menu page */
    }
}

void osa_menu_draw(float x_off, float x_squeeze) {
    if (menu.slot.resident < 0) return;
    const float t = (float)(timer_ms_gettime64() - menu.since) * 0.001f;
    const credits_art_row_t *row = &pack.row[menu.slot.resident];
    float uv[4];
    osa_window(row->start, row->end, t, uv);
    /* under the menu frame (z 1000) and the selected row's glow (940): the frame's own scrim panels dim it further under the text */
    picture_quad(&menu.slot.header, x_off + 320.0f - 320.0f * x_squeeze, x_off + 320.0f + 320.0f * x_squeeze, 1.0f, uv, colour(shz_smoothstepf(t * (1.0f / OSA_FADE_S), 0.0f, 1.0f)), 900.0f);
}
