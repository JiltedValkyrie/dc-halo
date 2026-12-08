/* Host test (MAP_STARTS P4): CAMP_WAKE aux 1 parks another thread (hs_evaluate_sleep, (sleep -1 <script>)), a plain wake resumes it, and the parked state is in the snapshot.
 * gcc -std=gnu17 -O2 -Wall -Wextra -Werror -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/campaign_park_test.c src/campaign.c -lm */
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
    snprintf(path, sizeof(path), "%s/campaign_park_test.dccp", dir);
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

int main(void) {
    /* track 0 "worker": g0 += 1, wait one tick, repeat.  track 1 "killer": 5 ticks, park the worker, 10 ticks, wake it. */
    static const campaign_predicate_t preds[7] = { { CAMP_P_CONST, 0, 1 }, { CAMP_P_GLOBAL, 0, 0 }, { CAMP_P_CONST, 0, 1 }, { CAMP_P_ADD, 0, 0 }, { CAMP_P_CONST, 0, 5 }, { CAMP_P_CONST, 0, 0 }, { CAMP_P_CONST, 0, 7 } };
    static campaign_track_t tracks[3] = { { 0, 4, 0, "worker" }, { 4, 10, 0, "killer" }, { 14, 3, 0, "saver" } };
    static campaign_instruction_t code[17] = {
        { CAMP_OP_SET, 0, 1, 3, 0 }, { CAMP_OP_DELAY, 0, 1, 0, 0 }, { CAMP_OP_JUMP, 0, 0, 0, 0 }, { CAMP_OP_END, 0, 0, 0, 0 },
        { CAMP_OP_DELAY, 4, 1, 0, 0 }, { CAMP_OP_EVENT, CAMP_WAKE, 0, 1, 0 }, { CAMP_OP_EVENT, CAMP_WAKE, 2, 1, 0 }, { CAMP_OP_DELAY, 4, 1, 0, 0 },
        { CAMP_OP_DELAY, 4, 1, 0, 0 }, { CAMP_OP_EVENT, CAMP_WAKE, 0, 0, 0 }, { CAMP_OP_EVENT, CAMP_WAKE, 2, 0, 0 }, { CAMP_OP_DELAY, 4, 1, 0, 0 },
        { CAMP_OP_EVENT, CAMP_WAKE, 2, 0, 0 }, { CAMP_OP_END, 0, 0, 0, 0 },
        { CAMP_OP_WAIT, 5, 1, 0, -1 }, { CAMP_OP_SET, 1, 6, 1, 0 }, { CAMP_OP_END, 0, 0, 0, 0 },
    };
    campaign_t c = { 0 };
    CHECK(load_package(&c, tracks, 3, code, 17, preds, 7) == 0);
    if (c.error[0]) printf("load: %s%c", c.error, 10);
    campaign_start(&c, 1);
    run(&c, 4);
    float before = c.state.globals[0];
    CHECK(before >= 3.0f);                                   /* the worker counts while it is not parked */
    run(&c, 3);                                              /* the killer parks it at tick 5 */
    CHECK(c.state.dormant[0] & 1u);
    float parked = c.state.globals[0];
    run(&c, 6);
    CHECK(c.state.globals[0] == parked);                     /* parked: no step */
    campaign_snapshot_t snap;
    campaign_save(&c, &snap);
    CHECK(snap.dormant[0] & 1u);                             /* the parked bit is in the snapshot (and in the VMU save: savegame.c put_bits dormant) */
    CHECK(c.state.globals[1] == 0.0f);                       /* the saver sleeps in its WAIT forever, parked or not */
    campaign_snapshot_t snap2;
    campaign_save(&c, &snap2);
    CHECK(campaign_restore(&c, &snap2) == 0);                /* a parked continuous thread is a valid saved state: the track is named by a park (b40 checkpoint after kill_all_continuous) */
    campaign_snapshot_t bad = snap2;
    bad.dormant[0] |= 1u << 1;                               /* the killer: no script parks it and it is not a dormant script */
    CHECK(campaign_restore(&c, &bad) == -1);
    run(&c, 6);                                              /* the killer wakes both: the worker runs, the parked saver SWALLOWS this first wake (hs_wake restores the flagged thread's previous sleep) */
    CHECK(!(c.state.dormant[0] & 1u) && c.state.globals[0] > parked);
    CHECK(c.state.globals[1] == 0.0f);
    run(&c, 12);                                             /* ... and the second wake ends its sleep: the save runs once */
    CHECK(c.state.globals[1] == 7.0f);
    campaign_free(&c);
    /* validate: aux 2 is refused, aux 1 of a track past the table too */
    code[5].c = 2;
    CHECK(load_package(&c, tracks, 3, code, 17, preds, 7) == -1);
    code[5].c = 1; code[5].b = 3;
    CHECK(load_package(&c, tracks, 3, code, 17, preds, 7) == -1);
    campaign_free(&c);
    printf(failed ? "campaign_park_test: FAILED\n" : "campaign_park_test: ok\n");
    return failed ? 1 : 0;
}
