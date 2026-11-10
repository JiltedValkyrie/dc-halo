/* Review #239 B-2 (networking H1, 2026-11-09): a broken compact object record ends the frame. The records decoded
 * before it are applied (their delta chains already advanced), and the world asks the host for a resync
 * (synchronized=0, retry_objects=1).
 * Host-side fixture with the server's encoder (tests/opence_compact_test.c): NOT native or Dreamcast evidence. */
#include "net/opence_world.h"
#include "net/dce_compact.h"
#include <stdio.h>
#include <string.h>
#include <math.h>

static unsigned checks, failures;
#define CHECK(x) do { checks++; if (!(x)) { failures++; printf("FAIL %d: %s\n", __LINE__, #x); } } while (0)

typedef struct { unsigned creates, states, deletes; uint8_t bytes[128 + 4 * 12]; } fixture_t;
static void put32(uint8_t *p, uint32_t x) { for (unsigned i = 0; i < 4; i++) p[i] = (uint8_t)(x >> (i * 8)); }
static int read_content(void *u, uint32_t off, void *out, size_t size) {
    fixture_t *f = u; if (off > sizeof f->bytes || size > sizeof f->bytes - off) return 0;
    memcpy(out, f->bytes + off, size); return 1;
}
static int create(void *u, const opence_world_definition_t *d, const opence_object_change_t *c, uint16_t *h) {
    fixture_t *f = u; (void)d; f->creates++; *h = (uint16_t)((uint32_t)c->object_id & 65535u); return 1;
}
static int change(void *u, const opence_world_object_t *b, const opence_object_change_t *c) { (void)u; (void)b; (void)c; return 1; }
static int destroy(void *u, const opence_world_object_t *b) { (void)b; ((fixture_t *)u)->deletes++; return 1; }
static int state(void *u, const opence_world_object_t *b, const opence_object_state_t *s) { (void)b; (void)s; ((fixture_t *)u)->states++; return 1; }
static int unit(void *u, unsigned slot, const opence_player_inbox_t *p) { (void)u; (void)slot; (void)p; return 1; }
static opence_world_ops_t ops = { .create = create, .change = change, .destroy = destroy, .state = state, .unit = unit };

static int slot_a = 17, slot_b = 99;
static void begin(opence_world_t *w, fixture_t *f) {
    memset(f, 0, sizeof *f); memset(w, 0, sizeof *w);
    static const char cls[4][4] = { {'b','i','p','d'}, {'w','e','a','p'}, {'e','q','i','p'}, {'v','e','h','i'} };
    for (unsigned i = 0; i < 4; i++) { put32(f->bytes + 128 + i * 12, 0x10000u + i); put32(f->bytes + 132 + i * 12, i); memcpy(f->bytes + 136 + i * 12, cls[i], 4); }
    opence_load_ticket_t t = {0}; t.generation = 1; t.revision = 7; t.sidecar_crc = 44; t.count = 2;
    t.slots[0] = (uint8_t)slot_a; t.slots[1] = (uint8_t)slot_b; t.local_slot = (uint8_t)slot_a;
    opence_content_t c = {4, 0, 0, 44, sizeof f->bytes};
    CHECK(opence_world_begin(w, &t, &c, read_content, f, &ops, f) == 1);
}
/* the framing of network_reliable.c: be16 (size<<4|8), type, count, u32 tick, then the entries */
static size_t frame(uint8_t *b, unsigned kind, unsigned count, unsigned tick, const uint8_t *payload, size_t payload_size) {
    unsigned size = (unsigned)payload_size + 8;
    b[0] = (uint8_t)((size << 4 | 8) >> 8); b[1] = (uint8_t)(size << 4 | 8);
    b[2] = (uint8_t)kind; b[3] = (uint8_t)count; put32(b + 4, tick);
    if (payload_size) memcpy(b + 8, payload, payload_size);
    return size;
}
static size_t objects_change(opence_world_t *w, fixture_t *f, uint8_t *m, int32_t index, int change, unsigned creates) {
    struct dce_change_context enc; struct dce_change c; uint8_t body[400]; size_t n = 0;
    dce_change_context_reset(&enc);
    memset(&c, 0, sizeof c); c.change = (uint8_t)change; c.object_index = index; c.definition_index = 0x10000; c.owner_player = 17; c.owner_team = -1;
    c.position[0] = 12.5f; c.position[1] = -3.25f; c.position[2] = 200.0f; c.forward[0] = 1; c.up[2] = 1;
    for (unsigned i = 0; i < 4; i++) for (unsigned j = 0; j < 3; j++) c.colors[i][j] = 0.5f;
    body[n++] = 1;   /* generation */
    size_t r = dce_change_encode(&enc, &c, body + n, sizeof body - n); if (!r) return 0; n += r;
    size_t size = frame(m, DCE_MESSAGE_OBJECT_CHANGES, 1, 10, body, n);
    CHECK(opence_world_take(w, m, size, OPENCE_DIST_TCP) == 1 && f->creates == creates);
    return size;
}
static size_t objects_create(opence_world_t *w, fixture_t *f, uint8_t *m) {
    CHECK(w->objects == 0);
    size_t n = objects_change(w, f, m, 0x20001, 0, 1);
    CHECK(w->objects == 1);
    return n;
}
static size_t key_record(uint8_t *body, size_t cap, unsigned time, int32_t index) {
    struct dce_object_chain chain; struct dce_object o; float fw[3] = {0, 1, 0}, up[3] = {0, 0, 1};
    memset(&chain, 0, sizeof chain); memset(&o, 0, sizeof o);
    o.object_index = index; o.flags = 0; o.time = time;
    o.position[0] = dce_position_quantize(100.5f); o.position[1] = dce_position_quantize(-7.0f); o.position[2] = dce_position_quantize(40.0f);
    o.axes = dce_axes_pack(fw, up);
    return dce_object_encode(&chain, 1, &o, body, cap);
}
static int synchronized(opence_world_t *w, unsigned tick) { uint8_t b[8]; frame(b, 8, 0, tick, NULL, 0); return opence_world_take(w, b, 8, OPENCE_DIST_TCP); }

int main(void) {
    opence_world_t w; fixture_t f; uint8_t m[1024]; uint8_t body[200];
    /* 1. one good record (a key for the object), then the second record is missing: count 2, one record of payload */
    begin(&w, &f);
    size_t n = objects_create(&w, &f, m);
    CHECK(n && synchronized(&w, 10) == 1 && w.synchronized && !w.retry_objects);
    size_t bn = key_record(body, sizeof body, 5, 0x20001); CHECK(bn > 0);
    n = frame(m, DCE_MESSAGE_OBJECT_STATES, 2, 12, body, bn);
    CHECK(opence_world_take(&w, m, n, OPENCE_DIST_UDP) == 0);
    CHECK(f.states == 1);                       /* the decoded record is applied, not dropped with the break */
    CHECK(!w.synchronized && w.retry_objects == 1 && !w.failure);   /* and the host is asked for a resync */
    CHECK(w.soft_count >= 1);
    opence_world_close(&w);

    /* 2. a broken first record (the frame ends before it): nothing applied, the host is asked for a resync */
    begin(&w, &f);
    n = objects_create(&w, &f, m);
    CHECK(n && synchronized(&w, 10) == 1);
    n = frame(m, DCE_MESSAGE_OBJECT_STATES, 2, 13, body, 0);
    CHECK(opence_world_take(&w, m, n, OPENCE_DIST_UDP) == 0);
    CHECK(f.states == 0 && !w.synchronized && w.retry_objects == 1 && !w.failure);
    opence_world_close(&w);

    /* 3. B-8: a reliable object stream breaks (a junk record in generation 1). Its later messages in that generation are
     * refused, and each refusal asks for the object set again (synchronized=0, retry_objects=1) instead of freezing silently. */
    begin(&w, &f);
    n = objects_create(&w, &f, m);
    CHECK(n && synchronized(&w, 10) == 1);
    body[0] = 1; memset(body + 1, 0xff, 12);
    n = frame(m, DCE_MESSAGE_OBJECT_CHANGES, 1, 14, body, 13);
    CHECK(opence_world_take(&w, m, n, OPENCE_DIST_TCP) == 0);
    CHECK(!w.synchronized && w.retry_objects == 1 && w.compact.failed);
    CHECK(synchronized(&w, 15) == 1 && w.synchronized);   /* the host confirms its set again (kind 8) */
    w.retry_objects = 0;
    n = frame(m, DCE_MESSAGE_OBJECT_CHANGES, 1, 16, body, 13);
    CHECK(opence_world_take(&w, m, n, OPENCE_DIST_TCP) == 0);
    CHECK(!w.synchronized && w.retry_objects == 1 && f.creates == 1);
    opence_world_close(&w);

    /* 4. C1-1: the slot hint never names a freed or other object. Object A (index 0x0001) is deleted, B (index 0x0101, the same
     * low byte) takes its slot; B's record binds to B, A's record finds nothing and asks for a resync. */
    begin(&w, &f);
    n = objects_create(&w, &f, m);
    CHECK(n && synchronized(&w, 10) == 1);
    n = objects_change(&w, &f, m, 0x20001, 1, 1); CHECK(n && w.objects == 0 && f.deletes == 1);
    n = objects_change(&w, &f, m, 0x20101, 0, 2); CHECK(n && w.objects == 1);
    bn = key_record(body, sizeof body, 6, 0x20101); CHECK(bn > 0);
    n = frame(m, DCE_MESSAGE_OBJECT_STATES, 1, 12, body, bn);
    CHECK(opence_world_take(&w, m, n, OPENCE_DIST_UDP) == 1 && f.states == 1 && w.synchronized);
    bn = key_record(body, sizeof body, 7, 0x20001); CHECK(bn > 0);
    n = frame(m, DCE_MESSAGE_OBJECT_STATES, 1, 13, body, bn);
    CHECK(opence_world_take(&w, m, n, OPENCE_DIST_UDP) == 0 && f.states == 1 && !w.synchronized && w.retry_objects == 1);
    opence_world_close(&w);

    printf("opence_world_resync: %u failures / %u checks\n", failures, checks);
    return failures ? 1 : 0;
}
