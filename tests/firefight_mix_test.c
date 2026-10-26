/* Host test of src/firefight_mix.h (FIREFIGHT's wave composer) over the rosters the hosts really resolve (census 2026-10-25: d40 and ffmaw the same data, b30). gcc -std=c11 -Wall -Wextra -Werror -I src tests/firefight_mix_test.c */
#include <stdio.h>
#include "firefight_mix.h"
#include "firefight_waves.h"   /* ff_wave_units: the director's count, kept in step */

static int failures;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %s:%d %s: ", __FILE__, __LINE__, #c); printf(__VA_ARGS__); printf("\n"); failures++; } } while (0)

#define M(w) (1u << (w))
/* What the host can give a kind instead of its own weapon: the weapon classes of the kind's animation graph (anims.json) that the host's weapons.bin has (level.c builds this at run time). */
static const uint16_t D40_GRUNT = M(FFM_W_PLASMA_PISTOL) | M(FFM_W_PLASMA_RIFLE) | M(FFM_W_NEEDLER);
static const uint16_t D40_ELITE = M(FFM_W_PISTOL) | M(FFM_W_PLASMA_PISTOL) | M(FFM_W_PLASMA_RIFLE) | M(FFM_W_NEEDLER);
static const uint16_t D40_FLOOD = M(FFM_W_PISTOL) | M(FFM_W_PLASMA_PISTOL) | M(FFM_W_RIFLE) | M(FFM_W_PLASMA_RIFLE) | M(FFM_W_NEEDLER) | M(FFM_W_SHOTGUN) | M(FFM_W_ROCKET);
static const uint16_t B30_GRUNT = M(FFM_W_PLASMA_PISTOL) | M(FFM_W_PLASMA_RIFLE) | M(FFM_W_NEEDLER);
static const uint16_t B30_JACKAL = M(FFM_W_PLASMA_PISTOL) | M(FFM_W_PLASMA_RIFLE) | M(FFM_W_NEEDLER);
static const uint16_t B30_ELITE = M(FFM_W_PISTOL) | M(FFM_W_PLASMA_PISTOL) | M(FFM_W_PLASMA_RIFLE) | M(FFM_W_NEEDLER);

typedef struct { unsigned kind; const char *variant; uint16_t mask; } host_row_t;
static const host_row_t d40_cov[] = {
    { 2, "grunt specops needler", D40_GRUNT }, { 4, "elite specops\\elite specops needler", D40_ELITE }, { 2, "grunt specops fuel rod", D40_GRUNT },
    { 4, "elite specops\\elite specops plasma rifle", D40_ELITE }, { 5, "hunter\\hunter", 0 },
};
static const host_row_t d40_flood[] = {
    { 7, "characters\\flood_infection\\flood_infection", 0 }, { 6, "floodcombat_human unarmed", D40_FLOOD }, { 8, "characters\\floodcarrier\\floodcarrier", 0 },
    { 6, "floodcombat_human pistol", D40_FLOOD }, { 6, "floodcombat_human plasma pistol", D40_FLOOD }, { 6, "floodcombat_human assault rifle", D40_FLOOD },
    { 6, "floodcombat elite unarmed", D40_FLOOD }, { 6, "floodcombat_human needler", D40_FLOOD }, { 6, "floodcombat_human plasma rifle", D40_FLOOD },
    { 6, "floodcombat elite pistol", D40_FLOOD }, { 6, "floodcombat elite assault rifle", D40_FLOOD }, { 6, "floodcombat_human shotgun", D40_FLOOD },
    { 6, "floodcombat elite needler", D40_FLOOD }, { 6, "floodcombat elite plasma pistol", D40_FLOOD }, { 6, "floodcombat elite plasma rifle", D40_FLOOD },
    { 6, "floodcombat elite shotgun", D40_FLOOD }, { 6, "floodcombat elite rocket launcher", D40_FLOOD },
};
static const host_row_t b30_cov[] = {
    { 2, "grunt minor plasma pistol", B30_GRUNT }, { 2, "grunt minor needler", B30_GRUNT }, { 2, "grunt major plasma pistol", B30_GRUNT },
    { 3, "jackal minor plasma pistol", B30_JACKAL }, { 4, "elite minor\\elite minor needler", B30_ELITE }, { 4, "elite minor\\elite minor plasma rifle", B30_ELITE },
    { 4, "elite stealth\\stealth elite plasma rifle", B30_ELITE }, { 4, "elite commander\\elite commander energy sword", B30_ELITE }, { 5, "hunter\\hunter", 0 },
};

static unsigned build(const host_row_t *rows, unsigned n, ffm_entry_t *e) {
    for (unsigned i = 0; i < n; i++) { e[i].kind = (uint8_t)ffm_kind_of(rows[i].kind, rows[i].variant); e[i].weapon = (uint8_t)ffm_weapon_of(rows[i].variant); e[i].override_mask = rows[i].mask; }
    return n;
}

static void host(const char *name, const host_row_t *rows, unsigned n) {
    ffm_entry_t e[FFM_ENTRIES];
    build(rows, n, e);
    for (uint32_t seed = 1; seed < 400; seed += 37)
        for (int wave = 1; wave <= 12; wave++) {
            ffm_plan_t p, q;
            const unsigned count = ff_wave_units(wave);
            CHECK(ffm_compose(&p, e, n, wave, count, seed) == count && p.count == count, "%s wave %d: %u units", name, wave, p.count);
            ffm_compose(&q, e, n, wave, count, seed);
            CHECK(!memcmp(&p, &q, sizeof(p)), "%s wave %d: not deterministic", name, wave);
            unsigned cost = 0, min_cost = 255;
            for (unsigned u = 0; u < p.count; u++) {
                const ffm_unit_t *x = &p.unit[u];
                const unsigned k = e[x->entry].kind;
                cost += ffm_kinds[k].cost;
                if (ffm_kinds[k].cost < min_cost) min_cost = ffm_kinds[k].cost;
                CHECK(ffm_weapon_wave[x->weapon] <= wave, "%s wave %d unit %u: %s before its wave", name, wave, u, ffm_weapon_names[x->weapon]);
                CHECK(x->weapon == e[x->entry].weapon || (e[x->entry].override_mask >> x->weapon & 1u), "%s: a weapon the host cannot give", name);
                if (wave <= 2) CHECK(x->weapon == FFM_W_NONE || x->weapon == FFM_W_PISTOL || x->weapon == FFM_W_PLASMA_PISTOL, "%s wave %d: %s", name, wave, ffm_weapon_names[x->weapon]);
                if (k == FFM_K_HUNTER) CHECK(wave >= 7 && u > 0, "%s: a hunter in wave %d at unit %u", name, wave, u);
                if (u == 0) CHECK(!ffm_kinds[k].heavy, "%s wave %d: a heavy first", name, wave);
            }
            const unsigned budget = ffm_budget(wave) > count * min_cost ? ffm_budget(wave) : count * min_cost;
            CHECK(cost <= budget, "%s wave %d: cost %u over %u", name, wave, cost, budget);
        }
}

int main(void) {
    host("d40 covenant", d40_cov, sizeof(d40_cov) / sizeof(d40_cov[0]));
    host("d40 flood", d40_flood, sizeof(d40_flood) / sizeof(d40_flood[0]));
    host("b30 covenant", b30_cov, sizeof(b30_cov) / sizeof(b30_cov[0]));
    /* the classification */
    CHECK(ffm_weapon_of("grunt minor plasma pistol") == FFM_W_PLASMA_PISTOL && ffm_weapon_of("floodcombat elite pistol") == FFM_W_PISTOL && ffm_weapon_of("hunter\\hunter") == FFM_W_FUEL_ROD, "weapon names");
    CHECK(ffm_kind_of(2, "grunt specops needler") == FFM_K_GRUNT_HIGH && ffm_kind_of(4, "elite commander\\elite commander energy sword") == FFM_K_COMMANDER && ffm_kind_of(6, "floodcombat_human unarmed") == FFM_K_FLOOD_UNARMED, "kind names");
    {   /* b30's waves 1-2 are grunts with plasma pistols (the minor needler grunt comes with its own needler from wave 5, or with a plasma pistol before) */
        ffm_entry_t e[FFM_ENTRIES];
        const unsigned n = build(b30_cov, sizeof(b30_cov) / sizeof(b30_cov[0]), e);
        ffm_plan_t p;
        ffm_compose(&p, e, n, 1, 9, 7u);
        for (unsigned u = 0; u < p.count; u++) CHECK(e[p.unit[u].entry].kind == FFM_K_GRUNT && p.unit[u].weapon == FFM_W_PLASMA_PISTOL, "b30 wave 1 unit %u", u);
        ffm_compose(&p, e, n, 10, 36, 7u);
        unsigned hunters = 0, commanders = 0;
        for (unsigned u = 0; u < p.count; u++) { hunters += e[p.unit[u].entry].kind == FFM_K_HUNTER; commanders += e[p.unit[u].entry].kind == FFM_K_COMMANDER; }
        CHECK(hunters <= 2 && commanders <= 1, "b30 wave 10 caps: %u hunters, %u commanders", hunters, commanders);
    }
    {   /* d40's Covenant has no minor grunt: its waves 1-3 are specops grunts with plasma pistols */
        ffm_entry_t e[FFM_ENTRIES];
        const unsigned n = build(d40_cov, sizeof(d40_cov) / sizeof(d40_cov[0]), e);
        ffm_plan_t p;
        ffm_compose(&p, e, n, 1, 9, 3u);
        for (unsigned u = 0; u < p.count; u++) CHECK(e[p.unit[u].entry].kind == FFM_K_GRUNT_HIGH && p.unit[u].weapon == FFM_W_PLASMA_PISTOL, "d40 wave 1 unit %u: %s", u, ffm_weapon_names[p.unit[u].weapon]);
    }
    {   /* DIFFICULTY (firefight_waves.h ff_kind_wave_at / ff_budget_at, as level.c firefight_spawn calls them): step 3 composes exactly today's plans; HEROIC's wave 5 can bring a wave 6 kind, NORMAL's never;
         * a harder step gets more threat, not only more grunts (the budget grows with the count) */
        const host_row_t *hosts[3] = { d40_cov, d40_flood, b30_cov };
        const unsigned counts[3] = { sizeof(d40_cov) / sizeof(d40_cov[0]), sizeof(d40_flood) / sizeof(d40_flood[0]), sizeof(b30_cov) / sizeof(b30_cov[0]) };
        for (int h = 0; h < 3; h++) {
            ffm_entry_t e[FFM_ENTRIES];
            const unsigned n = build(hosts[h], counts[h], e);
            for (uint32_t seed = 1; seed < 400; seed += 37)
                for (int wave = 1; wave <= 30; wave++) {
                    ffm_plan_t p, q;
                    const unsigned count = ff_wave_units_at(wave, FF_STEP_TODAY);
                    ffm_compose(&p, e, n, wave, count, seed);
                    ffm_compose_at(&q, e, n, wave, ff_kind_wave_at(wave, FF_STEP_TODAY), count, seed, ff_budget_at(ffm_budget(wave), FF_STEP_TODAY));
                    CHECK(!memcmp(&p, &q, sizeof(p)), "host %d wave %d: step 3 is not today's plan", h, wave);
                }
        }
        ffm_entry_t e[FFM_ENTRIES];
        const unsigned n = build(b30_cov, sizeof(b30_cov) / sizeof(b30_cov[0]), e);
        unsigned stealth[FF_STEPS] = { 0 };
        double threat[FF_STEPS] = { 0 };
        for (uint32_t seed = 1; seed < 4000; seed += 37)
            for (unsigned step = 2; step <= 5; step++) {
                ffm_plan_t p;
                ffm_compose_at(&p, e, n, 5, ff_kind_wave_at(5, step), ff_wave_units_at(5, step), seed, ff_budget_at(ffm_budget(5), step));
                for (unsigned u = 0; u < p.count; u++) stealth[step] += e[p.unit[u].entry].kind == FFM_K_ELITE_STEALTH;
                for (int wave = 7; wave <= 10; wave++) {
                    ffm_compose_at(&p, e, n, wave, ff_kind_wave_at(wave, step), ff_wave_units_at(wave, step), seed, ff_budget_at(ffm_budget(wave), step));
                    for (unsigned u = 0; u < p.count; u++) threat[step] += ffm_kinds[e[p.unit[u].entry].kind].cost;
                }
            }
        CHECK(stealth[FF_STEP_TODAY] == 0 && stealth[4] > 0, "b30 wave 5 stealth elites: NORMAL %u (want 0), HEROIC %u (want some)", stealth[FF_STEP_TODAY], stealth[4]);
        CHECK(threat[2] < threat[3] && threat[3] < threat[4] && threat[4] < threat[5], "b30 waves 7-10 threat by step: %.0f %.0f %.0f %.0f", threat[2], threat[3], threat[4], threat[5]);
    }
    {   /* round robin past the plan */
        ffm_entry_t e[FFM_ENTRIES];
        const unsigned n = build(b30_cov, 3, e);
        ffm_plan_t p;
        ffm_compose(&p, e, n, 1, 2, 1u);
        const ffm_unit_t *a = ffm_next(&p), *b = ffm_next(&p), *c = ffm_next(&p);
        CHECK(a && b && c == a, "round robin");
    }
    printf(failures ? "firefight_mix_test: %d FAILED\n" : "firefight_mix_test: ok\n", failures);
    return failures != 0;
}
