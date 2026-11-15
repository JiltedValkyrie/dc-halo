/* gcc -std=gnu17 -Wall -Wextra -Isrc tests/fx_test.c src/fx.c -lm */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fx.h"
#include "fx_trail.h"

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { failures++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)


/* ---- attachment emitters (CE fidelity B1): a DCAT blob built by hand ---- */
typedef struct {
    fx_att_header_t h;
    fx_sprite_t sprites[2];
    fx_seq_t seqs[2];
    fx_key_t keys[2];
    fx_tstate_t tstates[2];
    fx_gen_t gens[2];
    fx_event_t events[2];
    fx_effect_t effects[2];
    fx_inst_def_t insts[2];
    fx_loc_t locs[2];
    fx_point_t points[1];
} test_att_t;

static void put(test_att_t *t, int s, const void *at, uint32_t n) {
    t->h.section[s].offset = (uint32_t)((const uint8_t *)at - (const uint8_t *)t);
    t->h.section[s].count = n;
}

/* effect 0: an effe (event 0: delay `delay`, duration 1 s, one part generator: count 4 constant, life 2 s, add, fade out 1 s; event 1: no
 * particles); effect 1: a pctl (one type, one state 2 s looping, 30 particles/s by jet, a two key track: hold 0..1 s, blend to alpha 0 by 2 s) */
static void build_att(test_att_t *t, float delay, float skip) {
    memset(t, 0, sizeof(*t));
    t->h.magic = FX_ATT_MAGIC;
    t->h.version = FX_ATT_VERSION;
    t->sprites[0] = (fx_sprite_t){ .tag = 77, .bitmap = 0, .uv = { 0, 0, 0.5f, 0.5f } };
    t->sprites[1] = (fx_sprite_t){ .tag = 77, .bitmap = 1, .uv = { 0.5f, 0.5f, 1, 1 } };
    t->seqs[0] = (fx_seq_t){ 0, 2 };
    t->seqs[1] = (fx_seq_t){ 0, 1 };
    fx_gen_t *g = &t->gens[0];
    g->kind = FX_GEN_PART; g->blend = 1; g->location = 0; g->dist = 2; g->n_initial = 1; g->seq_first = 0;
    g->count_lo = g->count_hi = 4; g->vel_lo = g->vel_hi = 1.0f; g->rad_lo = g->rad_hi = 0.5f;
    g->tint_lo[0] = g->tint_hi[0] = 1; g->tint_lo[1] = g->tint_hi[1] = 1; g->tint_lo[2] = g->tint_hi[2] = 0.5f; g->tint_lo[3] = g->tint_hi[3] = 0.25f;
    g->dir[0] = 0; g->dir[1] = 0; g->dir[2] = 1;
    g->life_lo = g->life_hi = 2.0f; g->fade_out = 1.0f; g->ranim_lo = 1.0f; g->ranim_hi = 2.0f; g->fps_lo = g->fps_hi = 4.0f;
    g->lod_cutoff = 4.0f; g->size_k = 1.0f; g->flags = FXG_SELF_ILLUM;
    fx_gen_t *c = &t->gens[1];
    c->kind = FX_GEN_PCTL; c->key_first = 0; c->key_count = 2; c->tstate_first = 0; c->tstate_count = 1; c->flags = FXG_TYPE_LOOP;
    c->k[0] = 30.0f; c->k[1] = 0.0f;   /* jet: 30 a tick = 1 wu/s along the marker forward, no spread */
    t->keys[0] = (fx_key_t){ .t0_lo = 0, .t0_hi = 0, .t1_lo = 1, .t1_hi = 1, .size_lo = 0.1f, .size_hi = 0.1f,
                             .argb_lo = { 0.5f, 1, 1, 1 }, .argb_hi = { 0.5f, 1, 1, 1 }, .seq = 1, .blend = 0 };
    t->keys[1] = (fx_key_t){ .t0_lo = 2, .t0_hi = 2, .t1_lo = 2, .t1_hi = 2, .size_lo = 0.3f, .size_hi = 0.3f,
                             .argb_lo = { 0, 1, 1, 1 }, .argb_hi = { 0, 1, 1, 1 }, .seq = 1, .blend = 0 };
    t->tstates[0] = (fx_tstate_t){ .dur_lo = 2, .dur_hi = 2, .rate = 30, .min_count = 0, .scale = 1, .argb = { 1, 1, 1, 1 }, .anim = 1, .rot = 1, .create = 2 };
    t->events[0] = (fx_event_t){ .skip = skip, .delay_lo = delay, .delay_hi = delay, .dur_lo = 1, .dur_hi = 1, .gen_first = 0, .gen_count = 1 };
    t->events[1] = (fx_event_t){ .skip = 0, .delay_lo = 0, .delay_hi = 0, .dur_lo = 0.5f, .dur_hi = 0.5f, .gen_first = 0, .gen_count = 0 };
    t->effects[0] = (fx_effect_t){ .tag = 1, .kind = FX_GEN_PART, .loop_start = -1, .loop_stop = -1, .event_first = 0, .event_count = 2,
                                   .gen_first = 0, .gen_count = 1, .loc_count = 1 };
    t->effects[1] = (fx_effect_t){ .tag = 2, .kind = FX_GEN_PCTL, .loop_start = -1, .loop_stop = -1, .gen_first = 1, .gen_count = 1, .loc_count = 1 };
    t->insts[0] = (fx_inst_def_t){ .effect = 0, .loc_first = 0, .function = -1, .function_b = -1 };
    t->insts[1] = (fx_inst_def_t){ .effect = 1, .loc_first = 1, .function = -1, .function_b = -1 };
    t->locs[0] = (fx_loc_t){ 0, 1 };
    t->locs[1] = (fx_loc_t){ 0, 1 };
    t->points[0] = (fx_point_t){ .pos = { 0, 0, 1 }, .fwd = { 1, 0, 0 }, .left = { 0, 1, 0 }, .up = { 0, 0, 1 } };
    put(t, FX_ATT_SPRITES, t->sprites, 2); put(t, FX_ATT_SEQS, t->seqs, 2); put(t, FX_ATT_KEYS, t->keys, 2); put(t, FX_ATT_TSTATES, t->tstates, 1);
    put(t, FX_ATT_GENS, t->gens, 2); put(t, FX_ATT_EVENTS, t->events, 2); put(t, FX_ATT_EFFECTS, t->effects, 2); put(t, FX_ATT_INSTS, t->insts, 2);
    put(t, FX_ATT_LOCS, t->locs, 2); put(t, FX_ATT_POINTS, t->points, 1); put(t, FX_ATT_FUNCS, t->points, 0);
}

static unsigned live_of_gen(const fx_t *fx, unsigned gen1) {
    unsigned n = 0;
    for (int i = 0; i < FX_MAX; i++)
        n += fx->p[i].live && fx->p[i].emitter_type == gen1;
    return n;
}

static const fx_particle_t *oldest_of_gen(const fx_t *fx, unsigned gen1) {
    const fx_particle_t *p = NULL;
    for (int i = 0; i < FX_MAX; i++)
        if (fx->p[i].live && fx->p[i].emitter_type == gen1 && (!p || fx->p[i].age > p->age))
            p = &fx->p[i];
    return p;
}

/* v2 scripted effects (level.c att_effect_start / att_part): every scripted effect of a10_space (owner_kind 2) runs once in slot 0 of a fresh pool; its
 * particle-system parts start their owner_kind 3 instance in slot 1 (as level.c does), its sounds are counted. The x30 explosions must make a part system,
 * play a sound, make particles, and both emitters must finish (fx_emitter_done) within 30 s. */
static unsigned part_systems, part_sounds;
static fx_emitter_t *part_slot;
static fx_t *part_fx;
static void count_part(void *user, const fx_emitter_t *em, const fx_part_t *part, const float pos[3], const float r[9]) {
    const fx_emitters_t *e = user;
    (void)em;
    if (part->kind == FX_PART_SOUND) part_sounds++;
    if (part->kind != FX_PART_PCTL) return;
    for (uint32_t d = 0; d < e->count[FX_ATT_INSTS]; d++)
        if (e->insts[d].owner_kind == 3 && e->insts[d].effect == part->effect) {
            memcpy(part_slot->pos, pos, 12); memcpy(part_slot->r, r, 36);
            part_slot->light[0] = part_slot->light[1] = part_slot->light[2] = 1.0f;
            part_slot->rate_scale = 1.0f;
            fx_emitter_start(part_fx, part_slot, d);
            part_systems++;
            return;
        }
}
static void scripted_case(fx_t *fx, fx_emitters_t *real, fx_emitter_t *rem) {
    unsigned effects = 0, with_systems = 0;
    real->part_fn = count_part;
    real->part_user = real;
    for (uint32_t d = 0; d < real->count[FX_ATT_INSTS]; d++) {
        if (real->insts[d].owner_kind != 2) continue;
        fx_init(fx);
        fx_emitters_bind(fx, real);
        memset(rem, 0, 2 * sizeof(*rem));
        rem[0].r[0] = rem[0].r[4] = rem[0].r[8] = 1.0f;
        rem[0].light[0] = rem[0].light[1] = rem[0].light[2] = 1.0f;
        rem[0].rate_scale = 1.0f;
        fx_emitter_start(fx, &rem[0], d);
        part_slot = &rem[1]; part_fx = fx; part_systems = part_sounds = 0;
        unsigned peak = 0;
        int done0 = 0, done1 = 0, fr;
        for (fr = 0; fr < 900 && !(done0 && (done1 || !part_systems)); fr++) {
            if (!done0) fx_emitter_update(fx, &rem[0], 0, 1.0f / 30.0f, 1);
            if (part_systems && !done1) fx_emitter_update(fx, &rem[1], 1, 1.0f / 30.0f, 1);
            fx_update(fx, 1.0f / 30.0f);
            if (fx_live(fx) > peak) peak = fx_live(fx);
            done0 = fx_emitter_done(fx, &rem[0]);
            done1 = part_systems && fx_emitter_done(fx, &rem[1]);
        }
        effects++;
        if (part_systems) {
            with_systems++;
            CHECK(peak > 0, "scripted effect %u (tag %u): its particle system made particles", d, real->effects[real->insts[d].effect].tag);
            CHECK(done0 && done1, "scripted effect %u: effect and its particle system finished (frame %d)", d, fr);
        }
    }
    CHECK(effects >= 6 && with_systems >= 3, "a10_space scripted effects %u, with particle systems %u", effects, with_systems);
    printf("scripted_effects %u with_systems %u\n", effects, with_systems);
    real->part_fn = NULL;
}

static void run_real_file(const char *path) {
    static fx_t fx;
    FILE *f = fopen(path, "rb");
    CHECK(f != NULL, "open %s", path);
    if (!f)
        return;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *blob = malloc((size_t)n);
    int ok = blob && fread(blob, 1, (size_t)n, f) == (size_t)n;
    fclose(f);
    CHECK(ok, "read %s", path);
    fx_emitters_t real;
    memset(&real, 0, sizeof(real));
    int err = ok ? fx_emitters_parse(&real, blob, (uint32_t)n) : -1;
    CHECK(err == 0, "%s parses (%d)", path, err);
    if (!err && real.count[FX_ATT_INSTS]) {   /* run every instance ten seconds: particles made, all finite and data-driven */
        fx_emitter_t *rem = calloc(real.count[FX_ATT_INSTS], sizeof(*rem));
        real.emitter = rem;
        real.emitter_count = real.count[FX_ATT_INSTS];
        fx_init(&fx);
        fx_emitters_bind(&fx, &real);
        for (uint32_t i = 0; i < real.count[FX_ATT_INSTS]; i++) {
            rem[i].r[0] = rem[i].r[4] = rem[i].r[8] = 1.0f;
            rem[i].light[0] = rem[i].light[1] = rem[i].light[2] = 1.0f;
            rem[i].rate_scale = 1.0f;
            fx_emitter_start(&fx, &rem[i], i);
        }
        for (int fr = 0; fr < 300; fr++) {
            for (uint32_t i = 0; i < real.count[FX_ATT_INSTS]; i++)
                fx_emitter_update(&fx, &rem[i], i, 1.0f / 30.0f, 1);
            fx_update(&fx, 1.0f / 30.0f);
        }
        CHECK(fx_live(&fx) > 0, "%s: its emitters made particles", path);
        for (int i = 0; i < FX_MAX; i++)
            if (fx.p[i].live)
                CHECK(isfinite(fx.p[i].pos[0]) && isfinite(fx.p[i].pos[2]) && fx.p[i].tag && fx.p[i].emitter_type, "finite emitter particle");
        if (strstr(path, "a10_space"))
            scripted_case(&fx, &real, rem);
        fx_emitters_bind(&fx, NULL);
        free(rem);
    }
    free(blob);
}

static void emitter_cases(int argc, char **argv) {
    static test_att_t t;
    static fx_t fx;
    static fx_emitters_t e;
    static fx_emitter_t em[2];
    build_att(&t, 0.5f, 0.0f);
    memset(&e, 0, sizeof(e));
    CHECK(fx_emitters_parse(&e, (const uint8_t *)&t, sizeof(t)) == 0, "hand DCAT parses");
    CHECK(e.count[FX_ATT_INSTS] == 2 && e.count[FX_ATT_GENS] == 2, "counts");
    {   /* damage is refused */
        static test_att_t bad;
        fx_emitters_t e2;
        memset(&e2, 0, sizeof(e2));
        bad = t; bad.h.magic = 0;
        CHECK(fx_emitters_parse(&e2, (const uint8_t *)&bad, sizeof(bad)) < 0, "bad magic refused");
        bad = t; bad.seqs[0].count = 9;
        CHECK(fx_emitters_parse(&e2, (const uint8_t *)&bad, sizeof(bad)) < 0, "sequence past the sprites refused");
        bad = t; bad.insts[0].effect = 5;
        CHECK(fx_emitters_parse(&e2, (const uint8_t *)&bad, sizeof(bad)) < 0, "instance effect out of range refused");
        CHECK(fx_emitters_parse(&e2, (const uint8_t *)&t, 40) < 0, "short file refused");
    }
    fx_init(&fx);
    e.emitter = em;
    e.emitter_count = 2;
    fx_emitters_bind(&fx, &e);
    for (int k = 0; k < 2; k++) {
        memset(&em[k], 0, sizeof(em[k]));
        em[k].pos[0] = 10.0f;
        em[k].r[0] = em[k].r[4] = em[k].r[8] = 1.0f;
        em[k].light[0] = em[k].light[1] = em[k].light[2] = 1.0f;
        em[k].rate_scale = 1.0f;
        fx_emitter_start(&fx, &em[k], (unsigned)k);
    }
    /* effe: effects.c effect_set_event(0): the delay (0.5 s) passes first, then the 1 s duration spreads 4 particles (constant) */
    for (int f = 0; f < 12; f++)
        fx_emitter_update(&fx, &em[0], 0, 1.0f / 30.0f, 1);
    CHECK(live_of_gen(&fx, 1) == 0, "nothing during the delay (0.4 s), got %u", live_of_gen(&fx, 1));
    for (int f = 0; f < 12; f++)
        fx_emitter_update(&fx, &em[0], 0, 1.0f / 30.0f, 1);
    unsigned mid = live_of_gen(&fx, 1);
    CHECK(mid >= 1 && mid <= 3, "constant distribution: part of the 4 by mid duration, got %u", mid);
    unsigned event_made = mid;
    for (int f = 0; f < 8; f++) {   /* 0.8 .. 1.07 s: the oldest is 0.27 s old and on its second sprite */
        unsigned before = live_of_gen(&fx, 1);
        fx_emitter_update(&fx, &em[0], 0, 1.0f / 30.0f, 1);
        event_made += live_of_gen(&fx, 1) - before;
        fx_update(&fx, 1.0f / 30.0f);
    }
    const fx_particle_t *p = oldest_of_gen(&fx, 1);
    CHECK(p && p->tag == 77 && (p->flags & FX_ADDITIVE) && (p->flags & FX_FADE_TIMES), "data-driven additive sprite");
    CHECK(p && fabsf(p->pos[0] - 10.0f) < 1e-3f && p->pos[2] > 1.1f, "made at the marker (owner + point), moving up the marker's z");
    CHECK(p && fabsf(p->rgb[1] - 0.5f) < 1e-4f && fabsf(p->rgb[2] - 0.25f) < 1e-4f, "tint from the tag, self illuminated");
    CHECK(p && fx_particle_lod_cutoff(&fx, p) == 4.0f, "lod cutoff of a part generator");
    CHECK(p && p->bitmap == 1, "4 sprites/s: past 0.25 s on the second sprite (sub-bitmap 1)");
    {   /* render_particles.c fade: 1 until the last fade_out seconds, then remaining / fade_out; particle_get_radius lerp lo..hi */
        fx_particle_t q = *p;
        q.age = 0.5f; q.life = 2.0f;
        CHECK(fabsf(fx_fade(&q) - 1.0f) < 1e-5f, "full before fade out");
        q.age = 1.5f;
        CHECK(fabsf(fx_fade(&q) - 0.5f) < 1e-5f, "half in the last half of the fade out, got %f", fx_fade(&q));
        q.size0 = 0.5f; q.size1 = 1.0f; q.age = 1.0f;
        CHECK(fabsf(fx_size(&q) - 0.75f) < 1e-5f, "radius lerp");
    }
    for (int f = 0; f < 30; f++) {
        unsigned before = live_of_gen(&fx, 1);
        fx_emitter_update(&fx, &em[0], 0, 1.0f / 30.0f, f < 16);   /* the event ends at 1.5 s, then inactive: effect_stop */
        event_made += live_of_gen(&fx, 1) - before;
        fx_update(&fx, 1.0f / 30.0f);
    }
    CHECK(event_made == 4, "one whole event: 4 made, got %u", event_made);
    CHECK(live_of_gen(&fx, 1) == 0, "particles.c: past the last sprite of its only sequence the particle dies (2 sprites at 4/s)");
    /* inactive: effect_stop (no loop stop event): stopped, nothing more is made */
    for (int f = 0; f < 120; f++) {
        fx_emitter_update(&fx, &em[0], 0, 1.0f / 30.0f, 0);
        fx_update(&fx, 1.0f / 30.0f);
    }
    CHECK(live_of_gen(&fx, 1) == 0, "inactive effect: nothing alive, got %u", live_of_gen(&fx, 1));
    CHECK(em[0].flags & FXE_STOPPED, "effect stopped");
    /* skip rule (effects.c :2380-2389): event 1 with skip fraction 1 never runs; the effect stops after event 0 and restarts at event 0, which
     * is never rolled */
    build_att(&t, 0.0f, 1.0f);
    t.events[1].skip = 1.0f;
    CHECK(fx_emitters_parse(&e, (const uint8_t *)&t, sizeof(t)) == 0, "reparse");
    e.emitter = em;
    e.emitter_count = 2;
    fx_emitter_start(&fx, &em[0], 0);
    int saw_event1 = 0;
    unsigned made_total = 0;
    for (int f = 0; f < 90; f++) {
        unsigned before = live_of_gen(&fx, 1);
        fx_emitter_update(&fx, &em[0], 0, 1.0f / 30.0f, 1);
        made_total += live_of_gen(&fx, 1) - before;
        saw_event1 |= em[0].event == 1;
        fx_update(&fx, 1.0f / 30.0f);
    }
    CHECK(!saw_event1, "an event with skip fraction 1 never runs");
    CHECK(made_total >= 8, "event 0 runs again and again (skip 1 on it is not rolled), made %u", made_total);
    /* pctl: 30 /s jet along the marker forward; the key track: alpha 0.5 held 1 s, then blended to 0 at 2 s, then dead */
    fx_init(&fx);
    fx_emitters_bind(&fx, &e);
    fx_emitter_start(&fx, &em[1], 1);
    for (int f = 0; f < 30; f++) {
        fx_emitter_update(&fx, &em[1], 1, 1.0f / 30.0f, 1);
        fx_update(&fx, 1.0f / 30.0f);
    }
    unsigned made = live_of_gen(&fx, 2);
    CHECK(made >= 28 && made <= 31, "30 a second, got %u", made);
    CHECK(em[1].type[0].live == made, "live count follows the pool (%u vs %u)", em[1].type[0].live, made);
    p = oldest_of_gen(&fx, 2);
    CHECK(p && p->vel[0] > 0.9f && fabsf(p->alpha - 0.5f) < 1e-3f && fabsf(fx_size(p) - 0.1f) < 1e-4f, "jet forward, first key held");
    CHECK(p && p->owner == 2 && p->tag == 77 && !(p->flags & FX_ADDITIVE), "owner, sprite, alpha blend");
    for (int f = 0; f < 15; f++)
        fx_update(&fx, 1.0f / 30.0f);
    p = oldest_of_gen(&fx, 2);
    CHECK(p && p->age > 1.2f && p->alpha < 0.45f && fx_size(p) > 0.12f, "transition toward the last key (alpha falls, size grows)");
    for (int f = 0; f < 60; f++)
        fx_update(&fx, 1.0f / 30.0f);
    CHECK(live_of_gen(&fx, 2) == 0 && em[1].type[0].live == 0, "dead past the last key, live count 0 (%u)", em[1].type[0].live);
    /* the PARTICLES tier's rate scale: half */
    em[1].rate_scale = 0.5f;
    for (int f = 0; f < 30; f++) {
        fx_emitter_update(&fx, &em[1], 1, 1.0f / 30.0f, 1);
        fx_update(&fx, 1.0f / 30.0f);
    }
    made = live_of_gen(&fx, 2);
    CHECK(made >= 13 && made <= 16, "half rate: 15 a second, got %u", made);
    /* recycling keeps the live count honest: a small pool wraps over the emitter's particles */
    fx_set_cap(&fx, 8);
    CHECK(em[1].type[0].live == live_of_gen(&fx, 2), "cap kill keeps the count (%u vs %u)", em[1].type[0].live, live_of_gen(&fx, 2));
    for (int f = 0; f < 30; f++) {
        fx_emitter_update(&fx, &em[1], 1, 1.0f / 30.0f, 1);
        fx_update(&fx, 1.0f / 30.0f);
    }
    CHECK(em[1].type[0].live == live_of_gen(&fx, 2) && live_of_gen(&fx, 2) <= 8, "ring recycling keeps the count (%u vs %u)", em[1].type[0].live,
          live_of_gen(&fx, 2));
    fx_emitters_bind(&fx, NULL);
    CHECK(live_of_gen(&fx, 2) == 0, "unbinding kills emitter particles");
    for (int i = 1; i < argc; i++)   /* tests/test_fx.py passes the built bsp .att files */
        run_real_file(argv[i]);
}

/* ---- rocket / mortar exhaust puffs (fx_trail.h, DEPARTURE: pool-limit life per PARTICLES tier) ---- */
static void trail_cases(void) {
    static const unsigned tiers[5] = { 32, 64, 96, 128, 256 };   /* the four PARTICLES pool sizes (menu.c video_particle_cap: 96 since the settings diet) and the old 128 */
    static const float want_life[5] = { 0.5f, 1.0f, 1.5f, 2.0f, 2.4f };
    for (unsigned i = 0; i < 5; i++) {
        const float life = fx_trail_life(tiers[i]), alpha = fx_trail_alpha(life);
        CHECK(fabsf(life - want_life[i]) < 1e-5f, "trail life %.2f at %u slots", (double)life, tiers[i]);
        CHECK(FX_TRAIL_PUFFS_PER_SECOND * life <= 0.25f * (float)tiers[i] + 1e-4f, "one rocket within a quarter of %u slots", tiers[i]);
        CHECK(alpha > 0.0f && alpha <= 1.0f, "trail alpha in (0, 1] at %u slots", tiers[i]);
        CHECK(alpha * life <= FX_TRAIL_REF_LIFE + 1e-5f, "trail weight (alpha x life) at %u slots no more than the 0.6 s puff", tiers[i]);
        fx_t fx;
        fx_init(&fx);
        fx_set_cap(&fx, tiers[i]);
        const float pos[3] = { 0, 0, 0 };
        fx_trail(&fx, pos);
        const fx_particle_t *s = &fx.p[(fx.next + fx.cap - 1) % fx.cap];   /* the puff just spawned */
        CHECK(s->live && s->sheet == FX_SHEET_SMOKE, "trail spawns one smoke puff at %u slots", tiers[i]);
        CHECK(fabsf(s->life - life) < 1e-5f && fabsf(s->alpha - alpha) < 1e-5f, "trail puff takes its tier's life and alpha at %u slots", tiers[i]);
    }
    CHECK(fabsf(fx_trail_alpha(2.4f) - 0.25f) < 1e-5f, "256-slot puff starts at 0.25 alpha (OpenCE held 0.1-0.25)");
    CHECK(fx_trail_alpha(0.5f) == 1.0f && fx_trail_alpha(0.6f) == 1.0f, "a puff at or below the reference life starts at full alpha");
    /* the former single 0.6 s puff would have been 9 live of 32 slots (28 %), over the quarter, so 32 slots uses 0.5 s */
    CHECK(FX_TRAIL_PUFFS_PER_SECOND * FX_TRAIL_REF_LIFE > 0.25f * 32.0f, "0.6 s at 32 slots would exceed a quarter");
}

/* fx_needle_detonate (OpenCE `needle detonate`, projectiles.c:1434-1450): the lowest pool (32 slots) makes 8 particles (a flash, 6 spikes, 1 puff);
 * the others 7 to 11 (a flash, 5-8 spikes, 2 puffs). The scorch is one decal only when asked. Lifetimes: the flash 0.12 s, debris 0.3-0.5 s, smoke 0.9-1.3 s. */
static void needle_detonate_cases(void) {
    static const unsigned tiers[4] = { 32, 64, 128, 256 };
    const float pos[3] = { 1, 2, 3 }, up[3] = { 0, 0, 1 };
    for (unsigned i = 0; i < 4; i++) {
        for (int decal = 0; decal < 2; decal++) {
            fx_t fx;
            fx_init(&fx);
            fx_set_cap(&fx, tiers[i]);
            const unsigned decals0 = fx_decal_live(&fx);
            fx_needle_detonate(&fx, pos, up, decal);
            const unsigned live = fx_live(&fx), scorches = fx_decal_live(&fx) - decals0;
            CHECK(scorches == (unsigned)decal, "needle detonate at %u slots: %u scorch(es) with decal %d", tiers[i], scorches, decal);
            if (tiers[i] == 32) CHECK(live == 8, "lowest tier: 8 particles (%u)", live);
            else CHECK(live >= 7 && live <= 11, "tier %u: 7 to 11 particles (%u)", tiers[i], live);
            unsigned flash = 0, spikes = 0, puffs = 0;
            for (unsigned k = 0; k < FX_MAX; k++) {
                const fx_particle_t *p = &fx.p[k];
                if (!p->live) continue;
                if (p->sheet == FX_SHEET_FLASH) { flash++; CHECK(fabsf(p->life - 0.12f) < 1e-5f, "flash lives 0.12 s"); }
                else if (p->sheet == FX_SHEET_SPARK) {
                    spikes++;
                    CHECK(p->life >= 0.3f - 1e-5f && p->life <= 0.5f + 1e-5f, "debris lives 0.3 to 0.5 s (%f)", (double)p->life);
                    CHECK(p->size0 >= 0.015f - 1e-5f && p->size0 <= 0.035f + 1e-5f, "debris radius 0.015 to 0.035 wu (%f)", (double)p->size0);
                    CHECK(p->grav > 0.0f && p->flags == 0, "debris falls and is not additive");
                }
                else if (p->sheet == FX_SHEET_SMOKE) { puffs++; CHECK(p->life >= 0.9f - 1e-5f && p->life <= 1.3f + 1e-5f, "smoke lives 0.9 to 1.3 s (%f)", (double)p->life); }
            }
            CHECK(flash == 1, "one flash at %u slots (%u)", tiers[i], flash);
            if (tiers[i] == 32) CHECK(spikes == 6 && puffs == 1, "lowest tier: 6 spikes, 1 puff (%u, %u)", spikes, puffs);
            else CHECK(spikes >= 5 && spikes <= 8 && puffs == 2, "tier %u: 5 to 8 spikes, 2 puffs (%u, %u)", tiers[i], spikes, puffs);
            CHECK(flash + spikes + puffs == live, "every particle is one of the three (%u)", live);
        }
    }
    /* the scorch lies on the surface the needle stuck to (level.c passes its normal): a needle on a wall gets a wall decal, not a floor one */
    {
        fx_t wall;
        const float wall_n[3] = { 1.0f, 0.0f, 0.0f };
        fx_init(&wall);
        fx_set_cap(&wall, 32);
        fx_needle_detonate(&wall, pos, wall_n, 1);
        unsigned on_wall = 0;
        for (unsigned k = 0; k < FX_DECAL_MAX; k++) if (wall.d[k].live && fabsf(wall.d[k].n[0] - 1.0f) < 1e-5f && fabsf(wall.d[k].n[2]) < 1e-5f) on_wall++;
        CHECK(on_wall == 1, "a needle on a wall: its scorch's normal is the wall's (%u)", on_wall);
    }
    /* after 0.6 s the flash and the debris (lives up to 0.5 s) are gone and only the two smoke puffs (0.9 to 1.3 s) are left */
    fx_t fx;
    fx_init(&fx);
    fx_needle_detonate(&fx, up, up, 0);
    fx_update(&fx, 0.6f);
    unsigned other = 0, smoke = 0;
    for (unsigned k = 0; k < FX_MAX; k++) {
        if (!fx.p[k].live) continue;
        if (fx.p[k].sheet == FX_SHEET_SMOKE) smoke++;
        else other++;
    }
    CHECK(other == 0 && smoke == 2, "at 0.6 s only the two puffs are left (%u other, %u smoke)", other, smoke);
}

int main(int argc, char **argv) {
    fx_t fx;
    const float origin[3] = { 1, 2, 3 }, up[3] = { 0, 0, 1 };

    /* the arena's gravity scale (FIREFIGHT TERMINUS): a falling particle gains half the speed at 0.5, the old speed at 1.0 */
    {
        float fall[2];
        for (int pass = 0; pass < 2; pass++) {
            fx_set_gravity_scale(pass ? 0.5f : 1.0f);
            fx_init(&fx);
            const float uv[4] = { 0, 0, 1, 1 };
            fx_particle_t *q = fx_spawn_sprite(&fx, 0, 0, uv, 0, origin, 5.0f, 0.1f, 0.1f);
            CHECK(q != NULL, "gravity test particle");
            if (!q) continue;
            q->grav = 3.2f; q->drag = 0.0f; q->drag_k = 0.0f; q->vel[0] = q->vel[1] = q->vel[2] = 0.0f;
            for (int i = 0; i < 10; i++) fx_update(&fx, 0.1f);
            fall[pass] = fx.p[0].vel[2];
        }
        fx_set_gravity_scale(1.0f);
        CHECK(fall[0] < -3.0f && fall[0] > -3.3f, "full gravity: 1 s of fall gives %.3f", fall[0]);
        CHECK(fabsf(fall[1] - fall[0] * 0.5f) < 0.02f, "half gravity: %.3f vs %.3f", fall[1], fall[0] * 0.5f);
    }

    /* a body hit's blood: alpha-blended smoke sprites in the species colour inside the PARTICLES ring (trails held to cap / 8); its splat shares the scorches' decal ring */
    {
        const float dir[3] = { 1, 0, 0 }, purple[3] = { 0.525f, 0.133f, 0.569f };
        fx_init(&fx);
        fx_set_cap(&fx, 64);
        fx_blood_spatter(&fx, origin, dir, purple, 2, 0.1f, 20, 0.02f, 1.5f, 2.0f);
        CHECK(fx_live(&fx) == 2 + 8, "blood: 2 mists + 8 trails at cap 64 (%u live)", (unsigned)fx_live(&fx));
        unsigned tinted = 0, additive = 0;
        for (unsigned i = 0; i < FX_MAX; i++) if (fx.p[i].live) { tinted += fx.p[i].rgb[2] > fx.p[i].rgb[1]; additive += (fx.p[i].flags & FX_ADDITIVE) != 0; }
        CHECK(tinted == 10 && additive == 0, "blood: every particle purple (%u), none additive (%u)", tinted, additive);
        fx_set_decal_quality(&fx, 0);
        const unsigned cap = fx.decal_cap;
        fx_decal(&fx, origin, up, 0.1f);
        fx_blood_decal(&fx, origin, up, 0.2f, purple);
        CHECK(fx_decal_live(&fx) == 2 && !fx.d[0].blood && fx.d[1].blood && fx.d[1].rgb[2] == 145 && fabsf(fx.d[1].radius - 0.2f) < 1e-5f, "blood splat: next slot of the one decal ring, tinted");
        for (unsigned i = 0; i < cap; i++) fx_blood_decal(&fx, origin, up, 0.2f, purple);
        CHECK(fx_decal_live(&fx) == cap, "blood splats recycle the oldest at the scorches' cap %u (%u live)", cap, fx_decal_live(&fx));
    }

    /* 53 VF2b: a plasma bolt's impact: one additive flash and 5 sparks in the bolt's colour, thrown off the surface */
    {
        const float wall_normal[3] = { -1, 0, 0 };
        fx_init(&fx);
        fx_plasma_impact(&fx, origin, wall_normal, 0.2f, 0.9f, 0.4f);
        CHECK(fx_live(&fx) == 6 && fx_decal_live(&fx) == 0, "plasma impact: a flash and 5 sparks (%u live)", (unsigned)fx_live(&fx));
        unsigned flashes = 0, sparks = 0, off_wall = 0;
        for (unsigned i = 0; i < FX_MAX; i++) {
            if (!fx.p[i].live) continue;
            flashes += fx.p[i].sheet == FX_SHEET_FLASH; sparks += fx.p[i].sheet == FX_SHEET_SPARK;
            off_wall += fx.p[i].sheet == FX_SHEET_SPARK && fx.p[i].vel[0] < -0.1f && (fx.p[i].flags & FX_ADDITIVE) && fx.p[i].rgb[1] > fx.p[i].rgb[0];
        }
        CHECK(flashes == 1 && sparks == 5 && off_wall >= 4, "one flash, 5 additive green-ish sparks, most leaving the wall (%u %u %u)", flashes, sparks, off_wall);
    }

    /* 53 VF1: the smoke of a badly damaged vehicle: one grey smoke puff, drifting up, living about a second, never a scorch */
    fx_init(&fx);
    fx_smoke_plume(&fx, origin, 0.9f);
    CHECK(fx_live(&fx) == 1 && fx_decal_live(&fx) == 0 && fx.p[0].sheet == FX_SHEET_SMOKE && !(fx.p[0].flags & FX_ADDITIVE), "smoke plume: one smoke puff (live %u)", (unsigned)fx_live(&fx));
    CHECK(fx.p[0].vel[2] > 0.3f && fx.p[0].life >= 0.9f && fx.p[0].life <= 1.4f, "it drifts up (%.2f) and lives 0.9 to 1.4 s (%.2f)", fx.p[0].vel[2], fx.p[0].life);
    for (int i = 0; i < 20; i++) fx_update(&fx, 0.1f);
    CHECK(fx_live(&fx) == 0, "and is gone after 2 s");

    fx_init(&fx);
    fx_weapon_vent(&fx, origin);
    CHECK(fx_live(&fx)==1 && fx_decal_live(&fx)==0,"vent makes one particle and no scorch");
    CHECK(fx.p[0].sheet==FX_SHEET_VENT && (fx.p[0].flags & FX_ADDITIVE),"vent uses authored additive sheet");
    fx_update(&fx,0.1f);
    CHECK(fx.p[0].variant==3,"vent advances at source 30 fps");
    CHECK(fx.p[0].pos[2]>origin[2],"vent rises");
    fx_update(&fx,0.4f);
    CHECK(fx_live(&fx)==0,"vent expires without persistent glow");

    fx_init(&fx);
    CHECK(fx_live(&fx) == 0, "fresh pool empty");

    fx_muzzle(&fx, origin, 0);
    CHECK(fx_live(&fx) == 3, "muzzle spawns petal + white core + smoke, got %u", fx_live(&fx));
    CHECK(fx.p[1].sheet == FX_SHEET_FLASH && (fx.p[1].flags & FX_ADDITIVE) && fx.p[1].rgb[0] == 1.0f && fx.p[1].rgb[2] == 1.0f, "#182: the core is white, additive");
    CHECK(fx.p[1].size0 < fx.p[0].size0 && fx.p[1].size1 < fx.p[1].size0 && fx.p[0].size1 >= 0.10f, "#182: a small core shrinking inside a petal of r 0.10+");
    fx_update(&fx, 0.1f);
    CHECK(fx_live(&fx) == 1, "flash and core gone after 0.1 s, smoke stays, got %u", fx_live(&fx));
    fx_update(&fx, 1.0f);
    CHECK(fx_live(&fx) == 0, "all dead after 1.1 s");
    fx_init(&fx);
    fx_muzzle(&fx, origin, 1);
    fx_update(&fx, 0.1f);
    CHECK(fx_live(&fx) == 2, "#182: a plasma core outlasts the petal, got %u", fx_live(&fx));
    fx_init(&fx);

    fx_enemy_flash(&fx, origin, 0);
    CHECK(fx_live(&fx) == 2, "an enemy flash is a flash and a core, got %u", fx_live(&fx));
    CHECK(fx.p[(fx.next + FX_MAX - 2) % FX_MAX].size0 > 3.0f * FX_MUZZLE_PETAL1, "bigger than the player's muzzle flash");
    fx_update(&fx, 0.2f);
    CHECK(fx_live(&fx) == 0, "an enemy flash is gone in 0.2 s, no smoke left, got %u", fx_live(&fx));

    fx_impact(&fx, origin, up);
    CHECK(fx_live(&fx) == 5, "impact spawns 4 sparks + puff, got %u", fx_live(&fx));
    CHECK(fx_decal_live(&fx) == 1, "impact stamps one scorch, got %u", fx_decal_live(&fx));
    CHECK(fx.d[(fx.decal_next + fx.decal_cap - 1) % fx.decal_cap].radius < 0.06f, "bullet scorch tiny");
    unsigned spark = (fx.next + FX_MAX - 5) % FX_MAX;   /* first of the five just spawned */
    float z0 = fx.p[spark].pos[2];
    fx_update(&fx, 0.05f);
    CHECK(fx.p[spark].pos[2] > z0, "spark flies along the normal");
    for (int i = 0; i < 40; i++)
        fx_update(&fx, 0.05f);
    CHECK(fx_live(&fx) == 0, "impact fully expires");

    fx_explosion(&fx, origin, 2.5f);
    CHECK(fx_live(&fx) == 13, "explosion = flash + 6 fire + 6 smoke, got %u", fx_live(&fx));
    CHECK(fx_decal_live(&fx) >= 1, "explosion stamps a scorch");
    {
        const fx_decal_t *blast = &fx.d[(fx.decal_next + fx.decal_cap - 1) % fx.decal_cap];
        CHECK(blast->live && blast->radius > 0.3f, "blast scorch larger than a bullet, r=%f", blast->radius);
    }

    /* pool never overflows: oldest particles are recycled */
    for (int i = 0; i < 500; i++)
        fx_explosion(&fx, origin, 1.0f);
    CHECK(fx_live(&fx) <= FX_MAX, "pool stays bounded");
    for (int i = 0; i < FX_MAX; i++)
        CHECK(isfinite(fx.p[i].pos[0]) && isfinite(fx.p[i].pos[2]), "finite positions");

    /* VIDEO MORE particles: a cap of 32 wraps the ring at 32 and kills what lay past it */
    CHECK(fx.cap == FX_MAX, "fx_init: the whole pool");
    fx_set_cap(&fx, 32);
    CHECK(fx.cap == 32 && fx.next < 32 && fx_live(&fx) <= 32, "cap 32: live %u next %u", fx_live(&fx), fx.next);
    for (int i = 0; i < 500; i++)
        fx_explosion(&fx, origin, 1.0f);
    CHECK(fx_live(&fx) == 32, "cap 32 full, got %u", fx_live(&fx));
    for (int i = 32; i < FX_MAX; i++)
        CHECK(!fx.p[i].live, "nothing past the cap (%d)", i);
    fx_set_cap(&fx, 0);
    CHECK(fx.cap == 1, "cap clamps to 1");
    fx_set_cap(&fx, 9999);
    CHECK(fx.cap == FX_MAX, "cap clamps to FX_MAX");

    /* fade and size stay in range over a particle's life */
    fx_particle_t p = fx.p[0];
    p.live = 1; p.age = 0; p.life = 1; p.size0 = 1; p.size1 = 3;
    CHECK(fabsf(fx_fade(&p) - 1.0f) < 1e-5f && fabsf(fx_size(&p) - 1.0f) < 1e-5f, "birth fade/size");
    p.age = 2;
    CHECK(fx_fade(&p) == 0.0f && fabsf(fx_size(&p) - 3.0f) < 1e-5f, "clamped past death");

    /* VIDEO presets: Performance 24/8s, Balanced 64/22s, Fidelity 128/45s. Extra stamps die. */
    fx_init(&fx);
    fx_set_decal_quality(&fx, 0);
    CHECK(fx.decal_cap == 24 && fx.decal_quality == 0, "Performance cap");
    for (int i = 0; i < 40; i++)
        fx_decal(&fx, origin, up, 0.03f);
    CHECK(fx_decal_live(&fx) == 24, "Performance full, got %u", fx_decal_live(&fx));
    float life0 = fx.d[0].life;
    CHECK(life0 > 7.0f && life0 < 9.0f, "Performance life ~8s, got %f", life0);
    fx_set_decal_quality(&fx, 2);
    CHECK(fx.decal_cap == 128 && fx_decal_live(&fx) == 24, "Fidelity keeps the 24 live");
    fx_decal(&fx, origin, up, 1.0f);
    CHECK(fx.d[(fx.decal_next + fx.decal_cap - 1) % fx.decal_cap].life > 40.0f, "Fidelity life ~45s");
    fx_set_decal_quality(&fx, 1);
    CHECK(fx.decal_cap == 64, "Balanced cap");
    fx_decal_t fade = { .live = 1, .life = 10, .decay = 2, .age = 0 };
    CHECK(fabsf(fx_decal_fade(&fade) - 1.0f) < 1e-5f, "full intensity before decay");
    fade.age = 9.0f;
    CHECK(fabsf(fx_decal_fade(&fade) - 0.5f) < 1e-5f, "OpenCE fade in the last decay_time");
    fade.age = 10.0f;
    CHECK(fx_decal_fade(&fade) == 0.0f, "dead at lifetime");
    fade.life = 0.0f; fade.age = 100.0f; fade.live = 1;
    CHECK(fx_decal_fade(&fade) == 1.0f, "OpenCE lifetime 0 stays");

    /* sprite rectangles are valid and inside the sheet */
    for (unsigned s = 0; s < FX_SHEETS; s++) {
        CHECK(fx_sheet_tag(s) != 0, "sheet %u has a tag", s);
        for (unsigned v = 0; v < FX_VARIANTS; v++) {
            float uv[4];
            fx_sprite_uv(s, v, uv);
            CHECK(uv[0] >= 0 && uv[1] >= 0 && uv[2] <= 1 && uv[3] <= 1 && uv[0] < uv[2] && uv[1] < uv[3], "uv %u/%u", s, v);
        }
    }

    trail_cases();
    needle_detonate_cases();
    emitter_cases(argc, argv);

    puts(failures ? "FAILED" : "ok");
    return failures != 0;
}
