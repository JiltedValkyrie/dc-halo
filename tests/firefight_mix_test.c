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
    {   /* QUARANTINE (docs/archive/outpost/OUTPOST_MISSIONS.md 11): b30's Covenant + d40's Flood + the sentinels, one roster in group order */
        ffm_entry_t e[FFM_ENTRIES];
        unsigned n = build(b30_cov, 9, e);
        n += build(d40_flood, 17, e + n);
        static const host_row_t sent[] = { { 9, "sentinel", 0 }, { 9, "sentinel_defensive", 0 }, { 9, "sentinel major", 0 }, { 9, "sentinel_shielded major", 0 } };
        n += build(sent, 4, e + n);
        CHECK(n == 30 && n <= FFM_ENTRIES && FFM_ENTRIES == FF_ROSTER_MAX, "roster %u", n);
        CHECK((int)FFM_G_COVENANT == (int)FF_GROUP_COVENANT && (int)FFM_G_FLOOD == (int)FF_GROUP_FLOOD && (int)FFM_G_SENTINEL == (int)FF_GROUP_SENTINEL, "group order");
        CHECK(ffm_group_of(e[0].kind) == FFM_G_COVENANT && ffm_group_of(e[9].kind) == FFM_G_FLOOD && ffm_group_of(e[26].kind) == FFM_G_SENTINEL, "groups");
        /* free play's shares: in range, sum 100, stable for a seed, different wave to wave */
        unsigned distinct = 0; uint8_t last[3] = { 0 };
        for (int wave = 1; wave <= 12; wave++) {
            uint8_t a[3], b[3];
            ffm_quar_share(0xC0FFEEu, wave, a); ffm_quar_share(0xC0FFEEu, wave, b);
            CHECK(!memcmp(a, b, 3) && a[0] + a[1] + a[2] == 100 && a[2] >= FFM_QUAR_SENT_MIN && a[2] <= FFM_QUAR_SENT_MAX, "share wave %d: %u %u %u", wave, a[0], a[1], a[2]);
            CHECK(a[0] >= (100u - a[2]) * FFM_QUAR_COV_MIN / 100u && a[0] <= (100u - a[2]) * FFM_QUAR_COV_MAX / 100u, "covenant share wave %d", wave);
            distinct += memcmp(a, last, 3) != 0; memcpy(last, a, 3);
        }
        CHECK(distinct >= 8, "the make-up changes wave to wave (%u)", distinct);
        /* the split: always the wave's count; a group the host lacks gets nothing; KEYES's 0 sentinel share none */
        for (unsigned count = 1; count <= 40; count++) {
            const uint8_t q[3] = { 40, 40, 20 }, keyes[3] = { 50, 50, 0 };
            unsigned s[3];
            ffm_quar_split(count, q, 7u, s); CHECK(s[0] + s[1] + s[2] == count && s[2] == (count * 20u + 50u) / 100u, "split %u", count);
            ffm_quar_split(count, keyes, 7u, s); CHECK(s[2] == 0 && s[0] + s[1] == count, "keyes %u", count);
            ffm_quar_split(count, q, 3u, s); CHECK(s[2] == 0 && s[0] + s[1] == count, "no sentinel on the host %u", count);
            ffm_quar_split(count, q, 5u, s); CHECK(s[1] == 0 && s[0] + s[2] == count, "no flood on the host %u", count);
        }
        /* a mixed wave: full, its groups as split, a heavy never first, the Covenant's kinds at the COVENANT run's reach (stealth from 6, the commander only at 10) */
        const uint8_t q[3] = { 40, 40, 20 };
        for (uint32_t seed = 1; seed < 40; seed++)
            for (int wave = 1; wave <= FF_WAVES; wave++) {
                ffm_plan_t p, p2;
                const unsigned count = ff_wave_units(wave);
                CHECK(ffm_compose_mixed(&p, e, n, wave, wave, count, seed, ffm_budget(wave), q) == count && p.count == count, "full %u w%d", seed, wave);
                ffm_compose_mixed(&p2, e, n, wave, wave, count, seed, ffm_budget(wave), q);
                CHECK(!memcmp(&p, &p2, sizeof(p)), "deterministic");
                unsigned g[3] = { 0 }, want[3];
                ffm_quar_split(count, q, 7u, want);
                for (unsigned u = 0; u < p.count; u++) {
                    const unsigned k = e[p.unit[u].entry].kind;
                    g[ffm_group_of(k)]++;
                    CHECK(!(k == FFM_K_ELITE_STEALTH && wave < 6) && !(k == FFM_K_COMMANDER && wave < 10), "reach w%d kind %u", wave, k);
                }
                CHECK(g[0] == want[0] && g[1] == want[1] && g[2] == want[2], "groups w%d: %u %u %u", wave, g[0], g[1], g[2]);
                CHECK(count < 2 || !ffm_kinds[e[p.unit[0].entry].kind].heavy, "heavy first");
                /* GUESTS: the sword commander (entry 7) replaces normal elites, the count unchanged, never the first unit */
                const unsigned before = p.count;
                unsigned elites = 0;
                for (unsigned u = 1; u < p.count; u++) elites += ffm_is_plain_elite(e[p.unit[u].entry].kind);
                const unsigned placed = ffm_add_guests(&p, e, n, 7u, 3u);
                unsigned swords = 0;
                for (unsigned u = 0; u < p.count; u++) swords += p.unit[u].entry == 7u;
                CHECK(p.count == before && swords <= 3u && (elites < 3u || swords == 3u) && p.unit[0].entry != 7u, "guests w%d placed %u swords %u", wave, placed, swords);
                CHECK(ffm_add_guests(&p, e, n, 7u, 3u) == 0, "a second call adds none");
            }
        /* SPECIALS: the commander and the sentinels; when the cap is full a special waits for the next normal unit; only specials left: avoided */
        CHECK(ffm_is_special(FFM_K_COMMANDER) && ffm_is_special(FFM_K_SENTINEL) && ffm_is_special(FFM_K_SENTINEL_SHIELDED) && !ffm_is_special(FFM_K_ELITE_STEALTH) && !ffm_is_special(FFM_K_HUNTER), "specials");
        CHECK(FF_SPECIAL_CAP_BY_DIFFICULTY[FF_DIFF_EASY] == 1 && FF_SPECIAL_CAP_BY_DIFFICULTY[FF_DIFF_NORMAL] == 1 && FF_SPECIAL_CAP_BY_DIFFICULTY[FF_DIFF_HEROIC] == 2 && FF_SPECIAL_CAP_BY_DIFFICULTY[FF_DIFF_LEGENDARY] == 3 &&
              ffm_special_cap(99) == 3, "the special cap by difficulty");
        ffm_plan_t p;
        memset(&p, 0, sizeof(p));
        p.count = 3; p.unit[0].entry = 26; p.unit[1].entry = 7; p.unit[2].entry = 0;   /* sentinel, commander, grunt */
        int avoided = 0;
        const ffm_unit_t *u = ffm_next_avoiding(&p, e, &avoided);
        CHECK(u && u->entry == 0 && !avoided && p.unit[2].entry == 26, "the grunt first, the sentinel waits");
        u = ffm_next_avoiding(&p, e, &avoided);
        CHECK(u && avoided && ffm_is_special(e[u->entry].kind), "only specials left");
    }
    printf(failures ? "firefight_mix_test: %d FAILED\n" : "firefight_mix_test: ok\n", failures);
    return failures != 0;
}
