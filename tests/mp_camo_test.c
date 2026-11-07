/* tests/mp_camo_test.c (F15.k, her camo check: "shooting must reveal the player over a gradient"): src/mp_camo.h against OpenCE game/game_engine.c:5512-5551 and
 * units/units.c:5657-5706, with Blood Gulch's tag numbers (assault rifle ding 0.25 / regrowth 0.04, pistol 0.65 / 0.01, sniper 0.55 / 0). Run by tests/test_mp_engine.py MpCamo. */
#include <stdio.h>
#include "mp_camo.h"

static int failures;
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)
#define NEAR(a, b) ((a) - (b) < 1e-5f && (b) - (a) < 1e-5f)

/* the bots see a cloaked enemy at or below 0.5 (actor_perception.c:4183; level.c mp_level_bodies: b->camo = camo > 0.5) */
static int seen(float camo) { return !(camo > 0.5f); }

/* ticks of the regrowth from a shot until the shooter is hidden again (camo > 0.5) */
static int ticks_to_hide(float camo, uint8_t cause, float rate) {
    int t = 0;
    while (!(camo > 0.5f) && t < 1000) { mp_camo_grow(&camo, &cause, rate); t++; }
    return t;
}

int main(void) {
    /* the decrease: 0.1 by default, the ding when set, 0 for a weapon that does not depower */
    CHECK(NEAR(mp_camo_decrease(0.0f, 0u), 0.1f));
    CHECK(NEAR(mp_camo_decrease(0.25f, 0u), 0.25f));
    CHECK(mp_camo_decrease(0.25f, MP_CAMO_NO_DEPOWER) == 0.0f);
    CHECK(mp_camo_decrease(0.0f, MP_CAMO_NO_DEPOWER | 0x800u) == 0.0f);

    /* the gradient: rifle shots from full camo, one by one: 0.75, 0.5 (seen), 0.25, 0.05 (the floor), 0.05 */
    float camo = 1.0f;
    uint8_t cause = 0;
    const float expect[] = { 0.75f, 0.5f, 0.25f, 0.05f, 0.05f };
    for (int i = 0; i < 5; i++) {
        mp_camo_fired(&camo, &cause, mp_camo_decrease(0.25f, 0u));
        CHECK(NEAR(camo, expect[i]) && cause == MP_CAMO_CAUSE_SHOT);
    }
    CHECK(!seen(0.75f) && seen(0.5f) && seen(0.05f));
    /* under the floor nothing happens (game_engine.c:5542: only while >= 0.05) */
    float low = 0.04f; uint8_t lc = 0;
    mp_camo_fired(&low, &lc, 0.25f);
    CHECK(NEAR(low, 0.04f) && lc == 0);

    /* the regrowth after a shot is the weapon's rate, back to 1 then the cause resets; with no cause or no rate 1/120 */
    CHECK(NEAR(mp_camo_regrowth(MP_CAMO_CAUSE_SHOT, 0.04f), 0.04f));
    CHECK(NEAR(mp_camo_regrowth(0, 0.04f), 1.0f / 120.0f));
    CHECK(NEAR(mp_camo_regrowth(MP_CAMO_CAUSE_SHOT, 0.0f), 1.0f / 120.0f));
    int t = 0;
    while (camo < 1.0f && t < 1000) { mp_camo_grow(&camo, &cause, 0.04f); t++; }
    CHECK(camo == 1.0f && cause == 0 && t == 24);   /* 0.05 -> 1.0 at 0.04 a tick: 24 ticks (0.8 s) */
    mp_camo_grow(&camo, &cause, 0.04f);
    CHECK(camo == 1.0f && cause == 0);

    /* her check, per weapon from full camo: one shot, how long the bots see the shooter */
    camo = 1.0f; cause = 0;
    mp_camo_fired(&camo, &cause, mp_camo_decrease(0.25f, 0u));   /* rifle: 0.75, never seen by one shot */
    CHECK(!seen(camo));
    camo = 1.0f; cause = 0;
    mp_camo_fired(&camo, &cause, mp_camo_decrease(0.65f, 0u));   /* pistol: 0.35, seen 16 ticks (0.53 s) at 0.01 */
    CHECK(seen(camo) && ticks_to_hide(camo, cause, 0.01f) == 16);
    camo = 1.0f; cause = 0;
    mp_camo_fired(&camo, &cause, mp_camo_decrease(0.55f, 0u));   /* sniper: 0.45, rate 0 -> 1/120: seen 7 ticks */
    CHECK(seen(camo) && ticks_to_hide(camo, cause, 0.0f) == 7);
    camo = 1.0f; cause = 0;
    mp_camo_fired(&camo, &cause, mp_camo_decrease(1.0f, 0u));    /* rocket launcher: the floor, 0.05; seen 55 ticks (1.8 s) at 1/120 */
    CHECK(NEAR(camo, 0.05f) && ticks_to_hide(camo, cause, 0.0f) == 55);

    /* mpcamo.bin: a row found, a tag not in it (OpenCE's fallback 0 / 0), a bad file, a NaN field */
    struct { uint32_t magic, count; struct { uint32_t tag; float ding, rate; } row[2]; } blob = { MP_CAMO_MAGIC, 2, { { 160, 0.25f, 0.04f }, { 161, 0.65f, 0.01f } } };
    float d, r;
    CHECK(mp_camo_find(&blob, sizeof(blob), 161, &d, &r) == 1 && NEAR(d, 0.65f) && NEAR(r, 0.01f));
    CHECK(mp_camo_find(&blob, sizeof(blob), 7, &d, &r) == 0 && d == 0.0f && r == 0.0f);
    CHECK(mp_camo_find(&blob, 8 + 12, 161, &d, &r) == -1);   /* the count says 2 rows, the file holds 1 */
    blob.magic = 0;
    CHECK(mp_camo_find(&blob, sizeof(blob), 160, &d, &r) == -1);
    blob.magic = MP_CAMO_MAGIC;
    union { uint32_t u; float f; } nan = { 0x7FC00000u };
    blob.row[0].ding = nan.f;
    CHECK(mp_camo_find(&blob, sizeof(blob), 160, &d, &r) == 1 && d == 0.0f && NEAR(r, 0.04f));
    CHECK(mp_camo_find(NULL, 0, 160, &d, &r) == -1);

    /* F15.camo, a bot body's pickup (players.c:3919-3946, units.c:5648-5706): the 45 s timer, the climb 1/120 a tick, the end, the fall 1/120 to 0 */
    {
        float bc = 0.0f; uint16_t bt = 45u * 30u; uint8_t bcause = 0;
        int tick = 0, over_half = 0, full = 0;
        while (bt && tick < 5000) { mp_camo_tick(&bc, &bt, &bcause, 0.0f); tick++; if (!over_half && bc > 0.5f) over_half = tick; if (!full && bc >= 1.0f) full = tick; }
        CHECK(tick == 1350 && bt == 0 && NEAR(bc, 1.0f));   /* 45 s of ticks */
        CHECK(over_half >= 60 && over_half <= 61 && full >= 119 && full <= 121);   /* hidden about the 61st tick (the sum of 1/120 lands on 0.5 within a ulp), whole about the 120th */
        int fall = 0;
        while (bc > 0.0f && fall < 1000) { mp_camo_tick(&bc, &bt, &bcause, 0.0f); fall++; }
        CHECK(fall >= 119 && fall <= 121 && bc == 0.0f);    /* the flag is off: 1/120 down to 0, then it stays */
        mp_camo_tick(&bc, &bt, &bcause, 0.0f);
        CHECK(bc == 0.0f && bt == 0);
        bc = 1.0f; bt = 100; bcause = 0;                    /* a shot while it runs: the ding, then the weapon's regrowth rate */
        mp_camo_fired(&bc, &bcause, mp_camo_decrease(0.25f, 0u));
        CHECK(NEAR(bc, 0.75f) && bcause == MP_CAMO_CAUSE_SHOT);
        mp_camo_tick(&bc, &bt, &bcause, 0.04f);
        CHECK(NEAR(bc, 0.79f) && bt == 99);
        bc = 0.6f; bt = 0; bcause = 0;                      /* the timer over: a shot dings only while the value is at least 0.05, and it keeps falling */
        mp_camo_tick(&bc, &bt, &bcause, 0.04f);
        CHECK(NEAR(bc, 0.6f - 1.0f / 120.0f));
    }

    /* F15.camo, the cloak's look and a hit (units.c:7086): CLOAK_MIN_ALPHA 0.20 at full camo, linear up from none; a hit lowers a camouflaged unit only */
    CHECK(NEAR(CLOAK_MIN_ALPHA, 0.20f));
    CHECK(mp_camo_cloak_alpha(0.0f) == 1.0f && mp_camo_cloak_alpha(-0.5f) == 1.0f);
    CHECK(NEAR(mp_camo_cloak_alpha(1.0f), 0.20f) && NEAR(mp_camo_cloak_alpha(2.0f), 0.20f));
    CHECK(NEAR(mp_camo_cloak_alpha(0.5f), 0.60f));
    {
        float hc = 1.0f;
        mp_camo_hit(&hc, 100, 0.3f);
        CHECK(NEAR(hc, 0.7f));
        mp_camo_hit(&hc, 100, 0.0f);                        /* a damage with no camo damage: nothing */
        CHECK(NEAR(hc, 0.7f));
        mp_camo_hit(&hc, 0, 0.3f);                          /* the flag is off (timer over): the value is falling anyway, a hit does not touch it */
        CHECK(NEAR(hc, 0.7f));
        mp_camo_hit(&hc, 100, 5.0f);                        /* to 0 at the lowest */
        CHECK(hc == 0.0f);
    }

    printf("mp_camo: %d failures\n", failures);
    return failures != 0;
}
