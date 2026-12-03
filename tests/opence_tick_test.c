/* Contract harness, not a replacement game_tick and not gameplay evidence. */
#include "net/opence_tick.h"
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static unsigned checks, failures;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; printf("FAIL %d: %s\n", __LINE__, #x); } } while (0)
static void life(opence_player_state_t *p) {
    memset(p, 0, sizeof *p);
    p->active = 1; p->content_revision = 7;
    p->roster[0] = 3; p->roster[1] = 19; p->count = 2; p->local_slot = 1;
    opence_player_inbox_t *b = &p->player[1];
    b->local_generation = 11; b->native_id = 0x23450006; b->host_tick = 100;
    b->valid = OPENCE_PLAYER_CLOCK | OPENCE_PLAYER_BOUND | OPENCE_PLAYER_POSE | OPENCE_PLAYER_VITALITY;
    b->unit.flags = OPENCE_UNIT_ALIVE | OPENCE_UNIT_PLACED; b->unit.player = 19;
}
static void ready(opence_tick_t *s, opence_player_state_t *p, uint32_t tick) {
    opence_tick_init(s); life(p);
    CHECK(opence_tick_start(s, 9, 7, tick)); CHECK(opence_tick_bind(s, p) == 1);
    CHECK(opence_tick_ack_reset(s, s->epoch));
    opence_clock_update_t host = {5, 0, (int32_t)(tick > OPENCE_CLOCK_MAX_TIME ? OPENCE_CLOCK_MAX_TIME : tick), 0};
    CHECK(opence_tick_observe(s, &host) == OPENCE_CLOCK_UNCHANGED);
}
static void finish(opence_tick_t *s, unsigned n) {
    for (unsigned i = 0; i < n; ++i) {
        opence_tick_token_t token;
        uint32_t before = s->tick;
        CHECK(opence_tick_begin(s, &token)); CHECK(s->tick == before);
        CHECK(token.tick == before); CHECK(opence_tick_complete(s, &token));
        CHECK(s->tick == before + 1); CHECK(!opence_tick_complete(s, &token));
    }
}
/* F-MP-LOBBY-L4: roster sizes at bind: 0 refused (and the tick closed), 1 and 16 taken, 17, a local slot past the roster and one body twice refused */
static void roster_sizes(void) {
    opence_tick_t s; opence_player_state_t p;
    const unsigned counts[] = {0, 1, 16, 17};
    for (unsigned n = 0; n < 4; ++n) {
        opence_tick_init(&s); life(&p);
        const unsigned count = counts[n];
        p.count = (uint8_t)count; p.local_slot = count ? (uint8_t)(count - 1) : 0;
        for (unsigned i = 0; i < OPENCE_PLAYER_SLOTS; ++i) p.roster[i] = (uint8_t)(3 + i);
        CHECK(opence_tick_start(&s, 9, 7, 37));
        if (count == 1 || count == 16) CHECK(opence_tick_bind(&s, &p) == 1 && s.player_ready && s.identity.slot == count - 1);
        else CHECK(opence_tick_bind(&s, &p) == -1 && !s.active);
    }
    opence_tick_init(&s); life(&p); p.count = 1; p.local_slot = 1;   /* a second local slot in a roster of one */
    CHECK(opence_tick_start(&s, 9, 7, 37) && opence_tick_bind(&s, &p) == -1 && !s.active);
    opence_tick_init(&s); life(&p); p.count = 2; p.local_slot = 1; p.roster[0] = p.roster[1];   /* one body twice */
    CHECK(opence_tick_start(&s, 9, 7, 37) && opence_tick_bind(&s, &p) == -1 && !s.active);
}
static void hold_and_plan(void) {
    opence_tick_t s; opence_player_state_t p; opence_tick_token_t token;
    opence_tick_init(&s); life(&p);
    CHECK(!opence_tick_start(NULL, 9, 7, 37));
    CHECK(opence_tick_start(&s, 9, 7, 37));
    CHECK(s.tick == 37 && s.reset_pending && !s.player_ready);
    CHECK(opence_tick_frame(&s, 10.0f) == 0 && s.tick == 37 && s.fraction == 0);
    CHECK(!opence_tick_ack_reset(&s, s.epoch)); CHECK(!opence_tick_begin(&s, &token));
    CHECK(opence_tick_bind(&s, &p) == 1); CHECK(opence_tick_ack_reset(&s, s.epoch));
    CHECK(opence_tick_frame(&s, .01f) == 0 && s.tick == 37 && s.fraction > 0);
    CHECK(opence_tick_frame(&s, .1f) == 0 && s.tick == 37);
    CHECK(opence_clock_held(&s.clock)); CHECK(!opence_tick_begin(&s, &token));
    opence_clock_update_t host = {0, 0, -1, 0};
    CHECK(opence_tick_observe(&s, &host) == OPENCE_CLOCK_HOLD && s.tick == 37);
    host.game_time = 500;
    CHECK(opence_tick_observe(&s, &host) == OPENCE_CLOCK_CORRECT);
    CHECK(s.tick == 37 && s.target == 500 && s.fraction == 0 && s.reset_pending);
    CHECK(opence_tick_frame(&s, .9f) == 0 && s.tick == 37);
    CHECK(!opence_tick_ack_reset(&s, s.epoch - 1));
    CHECK(opence_tick_ack_reset(&s, s.epoch)); CHECK(s.tick == 500 && !s.due);
    CHECK(!opence_tick_ack_reset(&s, s.epoch)); CHECK(!opence_tick_begin(&s, &token));
    CHECK(opence_tick_frame(&s, 1.0f / 60.0f) == 0 && s.tick == 500);
    CHECK(opence_tick_frame(&s, 1.0f / 60.0f) == 1 && s.tick == 500);
    CHECK(opence_tick_begin(&s, &token)); CHECK(!opence_tick_begin(&s, &token));
    opence_tick_t before = s;
    CHECK(opence_tick_frame(&s, .1f) == -1 && !memcmp(&before, &s, sizeof s));
    CHECK(opence_tick_complete(&s, &token)); CHECK(s.tick == 501);
    CHECK(opence_tick_frame(&s, 2.5f) == 30 && s.tick == 501 && s.fraction == 0);
    finish(&s, 30); CHECK(s.tick == 531 && s.due == 0);
    CHECK(opence_tick_frame(&s, 0) == 0 && s.tick == 531);
}
static void correction_and_tokens(void) {
    opence_tick_t s; opence_player_state_t p; opence_tick_token_t token, bad;
    ready(&s, &p, 100);
    CHECK(opence_tick_frame(&s, .1f) == 3); CHECK(opence_tick_begin(&s, &token));
    bad = token; ++bad.tick; CHECK(!opence_tick_complete(&s, &bad));
    bad = token; ++bad.epoch; CHECK(!opence_tick_complete(&s, &bad));
    bad = token; ++bad.identity.connection; CHECK(!opence_tick_complete(&s, &bad));
    bad = token; ++bad.identity.revision; CHECK(!opence_tick_complete(&s, &bad));
    bad = token; ++bad.identity.slot; CHECK(!opence_tick_complete(&s, &bad));
    bad = token; ++bad.identity.player; CHECK(!opence_tick_complete(&s, &bad));
    CHECK(s.tick == 100 && s.reserved && s.due == 3);
    opence_clock_update_t host = {0xffffffffu, 0, 130, 0};
    CHECK(opence_tick_observe(&s, &host) == OPENCE_CLOCK_UNCHANGED);
    CHECK(s.clock.next_update_number == 0 && s.reserved);
    host.game_time = 131;
    CHECK(opence_tick_observe(&s, &host) == OPENCE_CLOCK_CORRECT);
    CHECK(s.tick == 100 && s.target == 131 && !s.reserved && !s.due && s.fraction == 0);
    CHECK(!opence_tick_complete(&s, &token)); uint32_t epoch = s.epoch;
    host.update_number = 0; host.game_time = 161;
    CHECK(opence_tick_observe(&s, &host) == OPENCE_CLOCK_UNCHANGED && s.epoch == epoch);
    host.game_time = 162;
    CHECK(opence_tick_observe(&s, &host) == OPENCE_CLOCK_CORRECT && s.epoch > epoch);
    CHECK(!opence_tick_ack_reset(&s, epoch)); CHECK(s.tick == 100 && s.target == 162);
    CHECK(opence_tick_ack_reset(&s, s.epoch) && s.tick == 162);
    host.game_time = 1;
    CHECK(opence_tick_observe(&s, &host) == OPENCE_CLOCK_UNCHANGED && s.tick == 162);
    CHECK(opence_tick_frame(&s, .04f) == 1); CHECK(opence_tick_begin(&s, &bad));
    CHECK(!opence_tick_complete(&s, &token)); CHECK(opence_tick_complete(&s, &bad));
    CHECK(s.tick == 163);
}
static void life_and_session(void) {
    opence_tick_t s; opence_player_state_t p; opence_tick_token_t old, token;
    ready(&s, &p, 37); CHECK(opence_tick_frame(&s, .1f) == 3);
    CHECK(opence_tick_begin(&s, &old));
    const uint32_t epoch = s.epoch;
    memset(&p.player[1], 0, sizeof p.player[1]); /* absent/dead unit is not absent player */
    CHECK(opence_tick_bind(&s, &p) == 1 && s.player_ready);
    CHECK(s.tick == 37 && !s.reset_pending && s.due == 3 && s.reserved);
    CHECK(opence_tick_complete(&s, &old));
    life(&p); ++p.player[1].local_generation; p.player[1].native_id += 0x10000;
    CHECK(opence_tick_bind(&s, &p) == 1 && s.epoch == epoch);
    CHECK(!s.reset_pending && s.tick == 38); finish(&s, 2);
    /* Vehicle eligibility is runtime authority's concern, not a clock pause. */
    p.player[1].unit.parts = OPENCE_UNIT_RIDING;
    CHECK(opence_tick_bind(&s, &p) == 1 && s.epoch == epoch);
    CHECK(opence_tick_frame(&s, .04f) == 1); CHECK(opence_tick_begin(&s, &token));
    ++p.roster[1];
    CHECK(opence_tick_bind(&s, &p) == -1 && !s.active);
    CHECK(!opence_tick_complete(&s, &token));
    CHECK(!opence_tick_ack_reset(&s, s.epoch));
    const uint32_t closed_epoch = s.epoch;
    CHECK(opence_tick_start(&s, 10, 7, 37)); CHECK(s.epoch > closed_epoch);
    life(&p); CHECK(opence_tick_bind(&s, &p) == 1); CHECK(opence_tick_ack_reset(&s, s.epoch));
    CHECK(opence_tick_frame(&s, 1) == 0 && opence_clock_held(&s.clock));
    CHECK(!opence_tick_complete(&s, &old));
    ++p.content_revision; CHECK(opence_tick_bind(&s, &p) == -1 && !s.active);
    opence_tick_close(&s);
    CHECK(!s.active && !s.reserved && !s.due && !opence_tick_complete(&s, &old));
    ready(&s, &p, 0); p.roster[0] = p.roster[1];
    CHECK(opence_tick_bind(&s, &p) == -1 && !s.active);
}
static void bounds_and_sequences(void) {
    opence_tick_t s; opence_player_state_t p;
    ready(&s, &p, 0);
    const float invalid[] = { -1.0f, NAN, INFINITY, -INFINITY };
    for (unsigned i = 0; i < sizeof invalid / sizeof *invalid; ++i) {
        opence_tick_t copy = s;
        CHECK(opence_tick_frame(&s, invalid[i]) == -1 && !memcmp(&copy, &s, sizeof s));
    }
    CHECK(opence_tick_frame(&s, FLT_MAX) == 30 && s.tick == 0 && s.fraction == 0);
    finish(&s, 30);
    for (unsigned i = 0; i < 2000; ++i) {
        float seconds = (float)((i * 71u) % 83u) / 1000.0f;
        uint32_t before = s.tick;
        int n = opence_tick_frame(&s, seconds);
        CHECK(n >= 0 && n <= 30 && s.tick == before);
        CHECK(s.fraction >= 0 && s.fraction < .034f);
        finish(&s, (unsigned)n); CHECK(s.tick == before + (unsigned)n);
    }
    ready(&s, &p, OPENCE_CLOCK_MAX_TIME - 1u);
    CHECK(opence_tick_frame(&s, .1f) == 3); finish(&s, 3);
    CHECK(s.tick == OPENCE_CLOCK_MAX_TIME + 2u);
    ready(&s, &p, INT32_MAX - 1u);
    CHECK(opence_tick_frame(&s, 2) == 1); finish(&s, 1);
    opence_tick_t final = s;
    CHECK(s.tick == INT32_MAX && opence_tick_frame(&s, 2) == -1 && !memcmp(&final, &s, sizeof s));
    s.epoch = UINT32_MAX; opence_tick_close(&s);
    CHECK(!s.active && !opence_tick_start(&s, 9, 7, 0));
    CHECK(s.epoch == UINT32_MAX && !s.active);
}
int main(void) {
    roster_sizes(); hold_and_plan(); correction_and_tokens(); life_and_session(); bounds_and_sequences();
    printf("opence_tick: %u failures / %u checks; state=%zu token=%zu\n",
           failures, checks, sizeof(opence_tick_t), sizeof(opence_tick_token_t));
    return failures != 0;
}
