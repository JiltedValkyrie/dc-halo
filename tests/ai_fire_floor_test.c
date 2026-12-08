/* Host: gcc -std=gnu17 -O2 -ffast-math -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include "-Dmemalign(a,n)=malloc(n)" tests/ai_fire_floor_test.c src/weapon.c src/collision.c -lm -o build/ai_fire_floor_test.exe
 * ./ai_fire_floor_test assets_build/<map>/weapons.bin ...
 * Nothing the AI fires is ever zero apart (F-AI-FIRE-FLOOR): for every actor variant of each weapons.bin the fire model runs 300 ticks bursting with a clear line and the pulls are
 * counted: no two pulls are fewer than 2 ticks apart, except a trigger whose own rate is over 15 / s (the sentinel beam, 30 / s, one pull a tick). A variant with a gun name but
 * trigger and no weapon kind is listed (the sword elites' energy sword: melee only, gameplay.c melee_only_weapon, nothing is pulled). */
#include <stdio.h>
#include <string.h>
#define AI_FIRE_IMPLEMENTATION
#include "weapon.h"
#include "ai_fire.h"

static int clear_line(void *user, const float aim[3]) { (void)user; (void)aim; return 1; }

/* The cases no shipped variant has, built by hand: a variant with rate 0 on a trigger with no rate (rof 0), and on no trigger at all (-> an unlimited weapon): a pull every 2 ticks at most. */
static int synthetic(int with_trigger) {
    wpn_ai_fire_t p; memset(&p, 0, sizeof(p));
    p.first_burst_delay_lo = p.first_burst_delay_hi = 0.1f;
    p.burst_duration_lo = p.burst_duration_hi = 3.0f;
    p.burst_separation_lo = p.burst_separation_hi = 0.5f;
    ai_fire_in_t in; memset(&in, 0, sizeof(in));
    in.p = &p; in.fire = 1; in.rows = (ai_fire_rows_t){ 1, 1, 1, 1, 1 };
    in.target_ticks = 1000; in.target[0] = 6.0f;
    if (with_trigger) { in.rof_accel = in.rof_decel = 255; }   /* rof_initial = rof_final = 0 */
    ai_fire_t f; memset(&f, 0, sizeof(f));
    uint32_t rng = 7u; float aim[3];
    int last = -1, bad = 0, pulls = 0;
    for (int tick = 0; tick < 300; tick++) {
        if (!ai_fire_step(&f, &in, &rng, clear_line, NULL, aim)) continue;
        pulls++;
        if (last >= 0 && tick - last < 2 && tick - last >= 0 && last / 100 == tick / 100) bad++;
        last = tick;
    }
    printf("SYNTH rate 0, %s: %d pulls in 300 ticks, %d closer than 2 ticks\n", with_trigger ? "trigger rof 0" : "no trigger", pulls, bad);
    return bad != 0 || pulls < 10;
}

int main(int argc, char **argv) {
    int failed = synthetic(0) + synthetic(1);
    for (int a = 1; a < argc; a++) {
        if (weapon_defs_load_file(argv[a]) != 0) { printf("SKIP %s: not loadable\n", argv[a]); continue; }
        unsigned n = wpn_variant_count(), pulled = 0, exempt = 0, nameless = 0, worst = 255;
        for (unsigned i = 0; i < n; i++) {
            const wpn_variant_t *va = wpn_variant_at(i);
            const wpn_ai_fire_t *p = wpn_ai_fire_at(i);
            if (!va || !p) continue;
            const wpn_trigger_def_t *t = weapon_trigger_at(va->ai_trigger);
            const int armed = t != NULL;
            if (va->weapon_label[0] && weapon_kind_for_tag(va->weapon_tag) < 0 && !armed) { nameless++; printf("NOTRIGGER %s variant %u gun '%s' has no weapon kind and no trigger (melee only)\n", argv[a], i, va->weapon_label); }
            ai_fire_in_t in; memset(&in, 0, sizeof(in));
            in.p = p; in.fire = 1;
            in.rows = (ai_fire_rows_t){ 1, 1, 1, 1, 1 };
            in.target_ticks = 1000; in.head[2] = 0.3f; in.target[0] = 6.0f; in.target[2] = 0.3f;
            if (t) { ai_fire_trigger(&in, t); in.charge_ticks = ai_fire_charge_ticks(p, t); }
            const float top = t ? (t->rof_initial > t->rof_final ? t->rof_initial : t->rof_final) : 0.0f;
            const int fast = top > 15.0f;   /* a real 30 / s trigger (the sentinel beam) keeps its rate */
            ai_fire_t f; memset(&f, 0, sizeof(f));
            uint32_t rng = 0x9e3779b9u + i;
            float aim[3];
            int last = -1, first = 1;
            for (int tick = 0; tick < 300; tick++) {
                if (!ai_fire_step(&f, &in, &rng, clear_line, NULL, aim)) continue;
                pulled++;
                if (!first && !fast && tick - last < 2) { failed++; printf("FAIL %s variant %u (trigger %d rof %.2f..%.2f rate %.2f): pulls %d ticks apart\n", argv[a], i, (int)va->ai_trigger, t ? (double)t->rof_initial : -1.0, t ? (double)t->rof_final : -1.0, (double)p->rate_of_fire, tick - last); break; }
                if (!first && tick - last < (int)worst) worst = (unsigned)(tick - last);
                last = tick; first = 0;
            }
            exempt += fast;
        }
        printf("FLOOR %s: %u variants, %u pulls in 300 ticks each, %u at a rate over 15 / s, %u without a trigger, fewest ticks between pulls %u\n", argv[a], n, pulled, exempt, nameless, worst);
    }
    puts(failed ? "ai fire floor: FAILED" : "ai fire floor: checked");
    return failed != 0;
}
