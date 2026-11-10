/* Review #240 C1-2 (networking H1, 2026-11-09, reworked 2026-11-10): a burst of creates into a full object table counts toward
 * OPENCE_SOFT_RUN_MAX (200) as before PR #162: the match ends as a protocol failure. The restored rule is pinned here. The OpenCE
 * trace could not be made (network_objects.c absent from the pinned tree), so this is the default, not a proof. Host-side fixture
 * with the server's encoder: NOT native or Dreamcast evidence. */
#include "net/opence_world.h"
#include "net/dce_compact.h"
#include <stdio.h>
#include <string.h>

static unsigned checks, failures;
#define CHECK(x) do { checks++; if (!(x)) { failures++; printf("FAIL %d: %s\n", __LINE__, #x); } } while (0)

typedef struct { unsigned creates; uint8_t bytes[128 + 4 * 12]; } fixture_t;
static void put32(uint8_t *p, uint32_t x) { for (unsigned i = 0; i < 4; i++) p[i] = (uint8_t)(x >> (i * 8)); }
static int read_content(void *u, uint32_t off, void *out, size_t size) {
    fixture_t *f = u; if (off > sizeof f->bytes || size > sizeof f->bytes - off) return 0;
    memcpy(out, f->bytes + off, size); return 1;
}
static int create(void *u, const opence_world_definition_t *d, const opence_object_change_t *c, uint16_t *h) {
    fixture_t *f = u; (void)d; f->creates++; *h = (uint16_t)((uint32_t)c->object_id & 65535u); return 1;
}
static int change(void *u, const opence_world_object_t *b, const opence_object_change_t *c) { (void)u; (void)b; (void)c; return 1; }
static int destroy(void *u, const opence_world_object_t *b) { (void)u; (void)b; return 1; }
static int state(void *u, const opence_world_object_t *b, const opence_object_state_t *s) { (void)u; (void)b; (void)s; return 1; }
static int unit(void *u, unsigned slot, const opence_player_inbox_t *p) { (void)u; (void)slot; (void)p; return 1; }
static opence_world_ops_t ops = { .create = create, .change = change, .destroy = destroy, .state = state, .unit = unit };

static void begin(opence_world_t *w, fixture_t *f) {
    memset(f, 0, sizeof *f); memset(w, 0, sizeof *w);
    static const char cls[4][4] = { {'b','i','p','d'}, {'w','e','a','p'}, {'e','q','i','p'}, {'v','e','h','i'} };
    for (unsigned i = 0; i < 4; i++) { put32(f->bytes + 128 + i * 12, 0x10000u + i); put32(f->bytes + 132 + i * 12, i); memcpy(f->bytes + 136 + i * 12, cls[i], 4); }
    opence_load_ticket_t t = {0}; t.generation = 1; t.revision = 7; t.sidecar_crc = 44; t.count = 2;
    t.slots[0] = 17; t.slots[1] = 99; t.local_slot = 17;
    opence_content_t c = {4, 0, 0, 44, sizeof f->bytes};
    CHECK(opence_world_begin(w, &t, &c, read_content, f, &ops, f) == 1);
}
static size_t frame(uint8_t *b, unsigned kind, unsigned count, unsigned tick, const uint8_t *payload, size_t payload_size) {
    unsigned size = (unsigned)payload_size + 8;
    b[0] = (uint8_t)((size << 4 | 8) >> 8); b[1] = (uint8_t)(size << 4 | 8);
    b[2] = (uint8_t)kind; b[3] = (uint8_t)count; put32(b + 4, tick);
    if (payload_size) memcpy(b + 8, payload, payload_size);
    return size;
}

int main(void) {
    enum { PER_MESSAGE = 40, MESSAGES = 9 };   /* 360 creates into 128 slots: 232 capacity drops, past the run limit of 200 */
    static uint8_t frame_bytes[4096];
    opence_world_t w; fixture_t f;
    struct dce_change_context enc; dce_change_context_reset(&enc);
    begin(&w, &f);
    for (unsigned m = 0; m < MESSAGES; m++) {
        static uint8_t body[3800];
        size_t n = 0;
        body[n++] = 1;   /* generation */
        for (unsigned i = 0; i < PER_MESSAGE; i++) {
            struct dce_change c; memset(&c, 0, sizeof c);
            c.object_index = (int32_t)(0x30000u + m * PER_MESSAGE + i); c.definition_index = 0x10000; c.owner_player = 17; c.owner_team = -1;
            c.position[0] = (float)i; c.position[1] = (float)m; c.position[2] = 1; c.forward[0] = 1; c.up[2] = 1;
            for (unsigned k = 0; k < 4; k++) for (unsigned j = 0; j < 3; j++) c.colors[k][j] = 0.5f;
            size_t r = dce_change_encode(&enc, &c, body + n, sizeof body - n);
            CHECK(r > 0); if (!r) return 1;
            n += r;
        }
        size_t size = frame(frame_bytes, DCE_MESSAGE_OBJECT_CHANGES, PER_MESSAGE, 10, body, n);
        CHECK(size <= sizeof frame_bytes);
        (void)opence_world_take(&w, frame_bytes, size, OPENCE_DIST_TCP);
    }
    /* restored rule: the full table's drops count (logged once per site); OPENCE_SOFT_RUN_MAX of them end the match */
    CHECK(w.failure == OPENCE_WORLD_INVALID);
    CHECK(w.objects == 128 && f.creates == 128);
    CHECK(w.soft_count >= OPENCE_SOFT_RUN_MAX && (w.soft_mask & (UINT32_C(1) << OPENCE_SOFT_CAPACITY)));
    opence_world_close(&w);
    printf("opence_world_run: %u failures / %u checks\n", failures, checks);
    return failures ? 1 : 0;
}
