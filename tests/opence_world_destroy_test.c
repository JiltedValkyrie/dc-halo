/* Review #239 E17 (networking H1, 2026-11-09): a native destroy that fails keeps the world entry (the body may still exist), logs
 * once, and the host's next delete of the id retries it. The id is not forgotten, so a later create cannot duplicate the body.
 * Host-side fixture with the server's encoder: NOT native or Dreamcast evidence. */
#include "net/opence_world.h"
#include "net/dce_compact.h"
#include <stdio.h>
#include <string.h>

static unsigned checks, failures;
#define CHECK(x) do { checks++; if (!(x)) { failures++; printf("FAIL %d: %s\n", __LINE__, #x); } } while (0)

typedef struct { unsigned creates, deletes; int fail_destroy; uint8_t bytes[128 + 4 * 12]; } fixture_t;
static void put32(uint8_t *p, uint32_t x) { for (unsigned i = 0; i < 4; i++) p[i] = (uint8_t)(x >> (i * 8)); }
static int read_content(void *u, uint32_t off, void *out, size_t size) {
    fixture_t *f = u; if (off > sizeof f->bytes || size > sizeof f->bytes - off) return 0;
    memcpy(out, f->bytes + off, size); return 1;
}
static int create(void *u, const opence_world_definition_t *d, const opence_object_change_t *c, uint16_t *h) {
    fixture_t *f = u; (void)d; f->creates++; *h = (uint16_t)((uint32_t)c->object_id & 65535u); return 1;
}
static int change(void *u, const opence_world_object_t *b, const opence_object_change_t *c) { (void)u; (void)b; (void)c; return 1; }
static int destroy(void *u, const opence_world_object_t *b) {
    fixture_t *f = u; (void)b; f->deletes++;
    if (f->fail_destroy) { f->fail_destroy = 0; return 0; }
    return 1;
}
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
/* one kind 96 message with one change: a create (change 0) or a delete (change 1) of an index */
static size_t one_change(uint8_t *m, int32_t index, int change_kind, unsigned tick) {
    struct dce_change_context enc; struct dce_change c; uint8_t body[400]; size_t n = 0;
    dce_change_context_reset(&enc);
    memset(&c, 0, sizeof c); c.change = (uint8_t)change_kind; c.object_index = index;
    c.definition_index = 0x10000; c.owner_player = 17; c.owner_team = -1; c.forward[0] = 1; c.up[2] = 1;
    for (unsigned i = 0; i < 4; i++) for (unsigned j = 0; j < 3; j++) c.colors[i][j] = 0.5f;
    body[n++] = 1;
    size_t r = dce_change_encode(&enc, &c, body + n, sizeof body - n); if (!r) return 0; n += r;
    return frame(m, DCE_MESSAGE_OBJECT_CHANGES, 1, tick, body, n);
}

int main(void) {
    opence_world_t w; fixture_t f; uint8_t m[512]; size_t n;
    begin(&w, &f);
    n = one_change(m, 0x20001, 0, 10);
    CHECK(n && opence_world_take(&w, m, n, OPENCE_DIST_TCP) == 1 && w.objects == 1 && f.creates == 1);

    /* the native destroy fails once: the entry stays, the id stays known, the fact is logged (soft) and not applied */
    f.fail_destroy = 1;
    n = one_change(m, 0x20001, 1, 11);
    CHECK(n && opence_world_take(&w, m, n, OPENCE_DIST_TCP) == 1);
    CHECK(f.deletes == 1 && w.objects == 1 && opence_world_find(&w, 0x20001) != NULL);
    CHECK(w.soft_count == 1 && (w.soft_mask & (UINT32_C(1) << OPENCE_SOFT_DESTROY)));
    CHECK(!w.failure);

    /* the host's next delete of the id retries and removes it */
    n = one_change(m, 0x20001, 1, 12);
    CHECK(n && opence_world_take(&w, m, n, OPENCE_DIST_TCP) == 1);
    CHECK(f.deletes == 2 && w.objects == 0 && opence_world_find(&w, 0x20001) == NULL);
    opence_world_close(&w);

    /* a create whose index still holds an entry the native side refused to destroy does not duplicate it */
    begin(&w, &f);
    n = one_change(m, 0x20001, 0, 10);
    CHECK(n && opence_world_take(&w, m, n, OPENCE_DIST_TCP) == 1 && w.objects == 1);
    f.fail_destroy = 1;
    n = one_change(m, 0x30001, 0, 11);   /* same low 16 bits, another salt: the old body must go first */
    CHECK(n && opence_world_take(&w, m, n, OPENCE_DIST_TCP) == 1);
    CHECK(f.creates == 1 && w.objects == 1 && opence_world_find(&w, 0x20001) != NULL && opence_world_find(&w, 0x30001) == NULL);
    opence_world_close(&w);

    printf("opence_world_destroy: %u failures / %u checks\n", failures, checks);
    return failures ? 1 : 0;
}
