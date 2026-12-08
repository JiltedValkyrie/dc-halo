/* Host test (#391 R2): a save of one build of a map's package resumes in another build when the tables match and every live track's code is unchanged
 * (campaign_resume_prepare / campaign_resume_remap over the real campaign.c and campaign_load).
 * gcc -std=gnu17 -O2 -Wall -Wextra -Werror -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/campaign_resume_test.c src/campaign.c -lm */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "campaign.h"

static int failed;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); failed++; } } while (0)
typedef struct { char magic[4]; uint32_t version, bytes, hash, count[9], flags, reserved[2]; } header_t;

static int load_package(campaign_t *c, const campaign_track_t *tracks, unsigned track_count, const campaign_instruction_t *code, unsigned code_count,
                        const campaign_predicate_t *preds, unsigned pred_count) {
    static float globals[CAMPAIGN_MAX_GLOBALS];
    char path[512];
    const char *dir = getenv("TEMP");
    size_t body_size = track_count * sizeof(*tracks) + code_count * sizeof(*code) + pred_count * sizeof(*preds) + sizeof(globals);
    unsigned char *body = malloc(body_size), *at = body;
    header_t h;
    uint32_t hash = 2166136261u;
    if (!dir) dir = getenv("TMPDIR");
    if (!dir) dir = "/tmp";
    snprintf(path, sizeof(path), "%s/campaign_resume_test.dccp", dir);
    memset(globals, 0, sizeof(globals));
    memcpy(at, tracks, track_count * sizeof(*tracks)); at += track_count * sizeof(*tracks);
    memcpy(at, code, code_count * sizeof(*code)); at += code_count * sizeof(*code);
    memcpy(at, preds, pred_count * sizeof(*preds)); at += pred_count * sizeof(*preds);
    memcpy(at, globals, sizeof(globals));
    for (size_t i = 0; i < body_size; ++i) hash = (hash ^ body[i]) * 16777619u;
    memset(&h, 0, sizeof(h));
    memcpy(h.magic, "DCAM", 4); h.version = CAMPAIGN_VERSION; h.bytes = (uint32_t)(64 + body_size); h.hash = hash;
    h.count[5] = track_count; h.count[6] = code_count; h.count[7] = pred_count; h.count[8] = CAMPAIGN_MAX_GLOBALS;
    FILE *file = fopen(path, "wb");
    if (!file) { free(body); return -2; }
    fwrite(&h, 1, sizeof(h), file); fwrite(body, 1, body_size, file); fclose(file);
    free(body);
    int result = campaign_load(c, path);
    remove(path);
    return result;
}

static void run(campaign_t *c, int ticks) {
    static const float at[3] = { 0, 0, 0 };
    for (int i = 0; i < ticks; i++) {
        campaign_update(c, 1.0f / 30.0f, at);
        const campaign_event_t *e;
        while ((e = campaign_event(c))) { if (campaign_ack(c, e->id) < 0) { failed++; return; } campaign_update(c, 0.0f, at); }
    }
}

/* preds: 0 const 1, 1 global 0, 2 const 1, 3 add, 4 const 1000, 5 const 5, 6 const 2000 */
static const campaign_predicate_t preds[7] = { { CAMP_P_CONST, 0, 1 }, { CAMP_P_GLOBAL, 0, 0 }, { CAMP_P_CONST, 0, 1 }, { CAMP_P_ADD, 0, 0 },
                                               { CAMP_P_CONST, 0, 1000 }, { CAMP_P_CONST, 0, 5 }, { CAMP_P_CONST, 0, 2000 } };
#define LOOP_A { CAMP_OP_SET, 0, 1, 3, 0 }, { CAMP_OP_DELAY, 0, 1, 0, 0 }, { CAMP_OP_JUMP, 0, 0, 0, 0 }, { CAMP_OP_END, 0, 0, 0, 0 }

int main(void) {
    static campaign_t a, b;
    static campaign_snapshot_t snap;
    static campaign_resume_t r;
    /* build A: "short" (END), "loop" (g0 += 1 each tick), "long" (sleep 1000 ticks, g1 = 5) */
    static const campaign_track_t ta[3] = { { 0, 1, 0, "short" }, { 1, 4, 0, "loop" }, { 5, 3, 0, "long" } };
    static const campaign_instruction_t ca[8] = { { CAMP_OP_END, 0, 0, 0, 0 },
        { CAMP_OP_SET, 0, 1, 3, 0 }, { CAMP_OP_DELAY, 0, 1, 0, 0 }, { CAMP_OP_JUMP, 1, 0, 0, 0 }, { CAMP_OP_END, 0, 0, 0, 0 },
        { CAMP_OP_DELAY, 4, 1, 0, 0 }, { CAMP_OP_SET, 1, 5, 1, 0 }, { CAMP_OP_END, 0, 0, 0, 0 } };
    CHECK(load_package(&a, ta, 3, ca, 8, preds, 7) == 0 && a.table_key);
    run(&a, 10);
    snap = a.state;
    campaign_resume_prepare(&a, &snap, &r);
    CHECK(r.valid && r.table_key == a.table_key);
    CHECK((r.at_end[0] & 1u) && !(r.live[0] & 1u));            /* short: on its END */
    CHECK((r.live[0] & 2u) && r.rel[1] == 1);                  /* loop: in its DELAY */
    CHECK((r.live[0] & 4u) && r.rel[2] == 0);                  /* long: timing its first statement */
    const float g0 = snap.globals[0], waited = snap.wait[2];
    CHECK(g0 > 0 && waited > 0);

    /* build B: "short" grew (g2 = 5 before its END): every later track moves by one; the tables and the live tracks' code are the same */
    static const campaign_track_t tb[3] = { { 0, 2, 0, "short" }, { 2, 4, 0, "loop" }, { 6, 3, 0, "long" } };
    static const campaign_instruction_t cb[9] = { { CAMP_OP_SET, 2, 5, 1, 0 }, { CAMP_OP_END, 0, 0, 0, 0 },
        { CAMP_OP_SET, 0, 1, 3, 0 }, { CAMP_OP_DELAY, 0, 1, 0, 0 }, { CAMP_OP_JUMP, 2, 0, 0, 0 }, { CAMP_OP_END, 0, 0, 0, 0 },
        { CAMP_OP_DELAY, 4, 1, 0, 0 }, { CAMP_OP_SET, 1, 5, 1, 0 }, { CAMP_OP_END, 0, 0, 0, 0 } };
    CHECK(load_package(&b, tb, 3, cb, 9, preds, 7) == 0);
    CHECK(b.package_id != a.package_id && b.table_key == a.table_key);
    CHECK(campaign_track_hash(&a, 1) == campaign_track_hash(&b, 1) && campaign_track_hash(&a, 0) != campaign_track_hash(&b, 0));
    campaign_snapshot_t s2 = snap;
    CHECK(campaign_restore(&b, &s2) < 0);                         /* not without the remap */
    CHECK(campaign_resume_remap(&b, &s2, &r) == 0);
    CHECK(s2.pc[0] == 1 && s2.pc[1] == 3 && s2.pc[2] == 6 && s2.wait[2] == waited && s2.generation == b.package_id);
    CHECK(campaign_restore(&b, &s2) == 0);
    run(&b, 5);
    CHECK(b.state.globals[0] > g0 && b.state.globals[2] == 0.0f);   /* the loop goes on; the short track's new line never runs (it had ended) */

    /* build C: the live loop's code changed (sleeps 5 ticks): refused */
    static campaign_instruction_t cc[9];
    memcpy(cc, cb, sizeof(cc)); cc[3].a = 5;
    CHECK(load_package(&b, tb, 3, cc, 9, preds, 7) == 0 && b.table_key == a.table_key);
    s2 = snap;
    CHECK(campaign_resume_remap(&b, &s2, &r) < 0);

    /* build D: the long track's first statement changed (2000 ticks): it starts its sleep again, the rest resumes */
    memcpy(cc, cb, sizeof(cc)); cc[6].a = 6;
    CHECK(load_package(&b, tb, 3, cc, 9, preds, 7) == 0);
    s2 = snap;
    CHECK(campaign_resume_remap(&b, &s2, &r) == 0 && s2.pc[2] == 6 && s2.wait[2] == 0.0f && s2.delay_target[2] == -1.0f && s2.pc[1] == 3);

    /* build E: a track renamed: another table key, refused */
    static campaign_track_t te[3];
    memcpy(te, tb, sizeof(te)); strcpy(te[2].name, "longer");
    CHECK(load_package(&b, te, 3, cb, 9, preds, 7) == 0 && b.table_key != a.table_key);
    s2 = snap;
    CHECK(campaign_resume_remap(&b, &s2, &r) < 0);

    /* a version 9 save (no resume rows) never remaps */
    campaign_resume_t none;
    memset(&none, 0, sizeof(none));
    CHECK(load_package(&b, tb, 3, cb, 9, preds, 7) == 0);
    s2 = snap;
    CHECK(campaign_resume_remap(&b, &s2, &none) < 0);
    campaign_free(&a); campaign_free(&b);
    printf(failed ? "campaign resume: FAILED\n" : "campaign resume: ok\n");
    return failed != 0;
}
