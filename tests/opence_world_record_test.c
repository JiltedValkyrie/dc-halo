/* Review #239 B-4 (networking H1, 2026-11-09): the record callback's INVALID is an authority stop, and the match ends through the
 * world (failure set). Any other refusal of a record (UNSUPPORTED) stays a soft drop. Host-side fixture, not native evidence. */
#include "net/opence_world.h"
#include <stdio.h>
#include <string.h>

static unsigned checks, failures;
#define CHECK(x) do { checks++; if (!(x)) { failures++; printf("FAIL %d: %s\n", __LINE__, #x); } } while (0)

typedef struct { unsigned records; int result; uint8_t bytes[128 + 4 * 12]; } fixture_t;
static void put32(uint8_t *p, uint32_t x) { for (unsigned i = 0; i < 4; i++) p[i] = (uint8_t)(x >> (i * 8)); }
static int read_content(void *u, uint32_t off, void *out, size_t size) {
    fixture_t *f = u; if (off > sizeof f->bytes || size > sizeof f->bytes - off) return 0;
    memcpy(out, f->bytes + off, size); return 1;
}
static int create(void *u, const opence_world_definition_t *d, const opence_object_change_t *c, uint16_t *h) {
    (void)u; (void)d; *h = (uint16_t)((uint32_t)c->object_id & 65535u); return 1;
}
static int change(void *u, const opence_world_object_t *b, const opence_object_change_t *c) { (void)u; (void)b; (void)c; return 1; }
static int destroy(void *u, const opence_world_object_t *b) { (void)u; (void)b; return 1; }
static int state(void *u, const opence_world_object_t *b, const opence_object_state_t *s) { (void)u; (void)b; (void)s; return 1; }
static int unit(void *u, unsigned slot, const opence_player_inbox_t *p) { (void)u; (void)slot; (void)p; return 1; }
static int record(void *u, const opence_dist_view_t *v, int batched) {
    fixture_t *f = u; (void)v; (void)batched; f->records++; return f->result;
}
static opence_world_ops_t ops = { .create = create, .change = change, .destroy = destroy, .state = state, .unit = unit, .record = record };

static void begin(opence_world_t *w, fixture_t *f) {
    memset(f, 0, sizeof *f); memset(w, 0, sizeof *w);
    static const char cls[4][4] = { {'b','i','p','d'}, {'w','e','a','p'}, {'e','q','i','p'}, {'v','e','h','i'} };
    for (unsigned i = 0; i < 4; i++) { put32(f->bytes + 128 + i * 12, 0x10000u + i); put32(f->bytes + 132 + i * 12, i); memcpy(f->bytes + 136 + i * 12, cls[i], 4); }
    opence_load_ticket_t t = {0}; t.generation = 1; t.revision = 7; t.sidecar_crc = 44; t.count = 2;
    t.slots[0] = 17; t.slots[1] = 99; t.local_slot = 17;
    opence_content_t c = {4, 0, 0, 44, sizeof f->bytes};
    CHECK(opence_world_begin(w, &t, &c, read_content, f, &ops, f) == 1);
}
/* one pings message (kind 19, UDP, one 4-byte record) */
static size_t pings(uint8_t *b, unsigned tick) {
    unsigned size = 4 + 8;
    b[0] = (uint8_t)((size << 4 | 8) >> 8); b[1] = (uint8_t)(size << 4 | 8);
    b[2] = 19; b[3] = 1; put32(b + 4, tick);
    b[8] = 0; b[9] = 40; b[10] = 0; b[11] = 0;
    return size;
}

int main(void) {
    opence_world_t w; fixture_t f; uint8_t b[32];
    /* an authority stop (INVALID from the callback): the world fails and refuses what follows */
    begin(&w, &f); f.result = -1;
    (void)opence_world_take(&w, b, pings(b, 10), OPENCE_DIST_UDP);
    CHECK(f.records == 1 && w.failure == OPENCE_WORLD_INVALID && !w.soft_count);
    CHECK(opence_world_take(&w, b, pings(b, 11), OPENCE_DIST_UDP) == OPENCE_WORLD_INVALID && f.records == 1);
    opence_world_close(&w);

    /* an unsupported record: a soft drop, the match goes on */
    begin(&w, &f); f.result = -3;
    (void)opence_world_take(&w, b, pings(b, 10), OPENCE_DIST_UDP);
    CHECK(f.records == 1 && !w.failure && w.soft_count == 1);
    opence_world_close(&w);

    printf("opence_world_record: %u failures / %u checks\n", failures, checks);
    return failures ? 1 : 0;
}
