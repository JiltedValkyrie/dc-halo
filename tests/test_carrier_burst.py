"""GP_EVENT_CARRIER_BURST in src/level.c (carrier_burst): the level side of a popped Flood carrier, run on the host.

level.c needs KOS and the PVR, so this copies the real corpse state and the real carrier_burst block out of it into a small harness and drives it with gameplay.c's
own pop (a carrier shot dead pops at the end of its clip and emits the event).  What it pins (OpenCE units.c:10374 unit_update_animation -> unit_destroy :2689 ->
object_destroy then unit_test_spawning :1617 -> ai/actors.c:2866 actors_spawn_from_unit):
  * the carrier's body (its corpse) is gone with the pop;
  * a carrier whose spawn row has no encounter or squad (actors.c:2897), or that has no spawn row, makes no form and draws nothing from the gameplay stream;
  * a carrier with both draws the placement of every form from the gameplay stream in gameplay_burst_form's order (angle, speed, lift per form), so the stream is
    what a real spawn would leave;
  * each burst is counted; the infection forms are NOT spawned (the campaign layer has no runtime spawn rows: docs/CAMPAIGN_RUNTIME.md "Carrier burst").
No c-map has a campaign module yet: nothing here has run in a level.
"""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

HARNESS = r'''
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "campaign.h"
#include "corpse.h"
#include "gameplay.h"

static gameplay_t gameplay, reference;
static campaign_t campaign;
%(corpse_state)s
%(burst)s

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %%s:%%d: %%s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static unsigned bursts, draws_ok;
static uint32_t burst_rng_before, burst_rng_after;
static float burst_count_seen;
static unsigned expect_draw_forms;   /* how many forms the case says carrier_burst must draw */

/* combat_event's own dispatch for the carrier, around the real function: the rng is read on both sides of it */
static void on_event(void *user, unsigned kind, uint32_t id, const float pos[3], const float target[3]) {
    (void)user;
    if (kind != GP_EVENT_CARRIER_BURST) return;
    bursts++;
    burst_count_seen = target[0];
    burst_rng_before = gameplay.rng;
    memcpy(&reference, &gameplay, sizeof(reference));
    for (unsigned k = 0; k < expect_draw_forms * (unsigned)target[0]; k++) {   /* the draws a real spawn makes: gameplay_burst_form per form */
        float o[3], v[3];
        gameplay_burst_form(&reference, o, v);
    }
    carrier_burst(id, pos, target);
    burst_rng_after = gameplay.rng;
    draws_ok = reference.rng == gameplay.rng;
}
static const gameplay_world_t world = { NULL, NULL, on_event, NULL, NULL, NULL, NULL, NULL };

/* One carrier of spawn id `id` shot dead with its body in the pool; returns after the pop. encounter / squad: its spawn row (NULL row: no row) */
static void burst_case(uint32_t id, int has_row, uint32_t encounter, uint32_t squad, int with_corpse, unsigned forms_drawn, unsigned seed) {
    static campaign_spawn_t rows[8];
    memset(rows, 0, sizeof(rows));
    memset(&campaign, 0, sizeof(campaign));
    campaign.spawns = rows;
    campaign.spawn_count = has_row ? 8 : 2;
    rows[id < 8 ? id : 0].id = id;
    rows[id < 8 ? id : 0].encounter = encounter;
    rows[id < 8 ? id : 0].squad = squad;
    gameplay_init(&gameplay, 1, seed);
    memset(carrier_burst_log, 0, sizeof(carrier_burst_log));
    corpse_init(&corpse_pool);
    memset(corpse_vis, 0, sizeof(corpse_vis));
    bursts = 0; draws_ok = 0; expect_draw_forms = forms_drawn;
    float at[3] = { 30.0f, 0.0f, 0.0f };
    int slot = gameplay_spawn(&gameplay, id, 1, 777, GP_CARRIER, GP_FLOOD, at, 0.0f);
    CHECK(slot >= 0);
    if (slot < 0) return;
    gameplay.actors[slot].ai_flags |= GP_AI_BRAINDEAD;
    if (with_corpse) {
        corpse_spawn_t s = { .model_tag = 777, .actor_id = id, .pos = { 30.0f, 0.0f, 0.0f }, .start_tick = 0, .clip = 3, .clip_frames = 3 };
        CHECK(corpse_add(&corpse_pool, &s, 1) >= 0);
        CHECK(corpse_find_by_actor(&corpse_pool, id) >= 0);
        corpse_vis[corpse_find_by_actor(&corpse_pool, id)].valid = 1;
    }
    gameplay_set_death_duration(&gameplay, slot, 0.1f);
    gameplay_damage_actor(&gameplay, slot, 1.0e6f, &world);
    CHECK(gameplay.actors[slot].state == GP_DEAD && bursts == 0);
    for (int t = 0; t < 60 && !bursts; t++) {
        gameplay.accumulator = 0.0f;
        gameplay_update(&gameplay, GP_STEP, (const float[3]){ 0.0f, 0.0f, 0.0f }, &world);
    }
    CHECK(bursts == 1);
    for (int t = 0; t < 60; t++) gameplay_update(&gameplay, GP_STEP, (const float[3]){ 0.0f, 0.0f, 0.0f }, &world);
    CHECK(bursts == 1);   /* once */
    CHECK(corpse_find_by_actor(&corpse_pool, id) < 0);   /* object_delete: the body went with the pop */
    CHECK(carrier_burst_log[0] == 1);
    CHECK(draws_ok);
}

int main(void) {
    /* a carrier of a squad: the placement draws of 3 to 6 forms, none spawned */
    for (unsigned seed = 1; seed <= 24; seed++) {
        burst_case(3, 1, 2, 1, 1, 1, seed * 2654435761u + 7u);
        CHECK(burst_count_seen >= 3.0f && burst_count_seen <= 6.0f);
        CHECK(carrier_burst_log[1] == (unsigned)burst_count_seen && carrier_burst_log[2] == carrier_burst_log[1]);
        CHECK(burst_rng_after != burst_rng_before);   /* it drew */
    }
    /* encounter 0 / squad 0 are real indices (CAMPAIGN_NONE is the absence) */
    burst_case(3, 1, 0, 0, 1, 1, 99);
    CHECK(carrier_burst_log[1] >= 3);
    /* no encounter, or no squad (actors.c:2897): the body goes, nothing is drawn */
    burst_case(4, 1, CAMPAIGN_NONE, 1, 1, 0, 11);
    CHECK(carrier_burst_log[1] == 0 && burst_rng_after == burst_rng_before);
    burst_case(4, 1, 2, CAMPAIGN_NONE, 1, 0, 12);
    CHECK(carrier_burst_log[1] == 0 && burst_rng_after == burst_rng_before);
    /* a unit that has no spawn row at all (an id past the package's rows) */
    burst_case(5, 0, 0, 0, 1, 0, 13);
    CHECK(carrier_burst_log[1] == 0 && burst_rng_after == burst_rng_before);
    /* a carrier whose model had no death clip has no body to delete: no fault */
    burst_case(3, 1, 2, 1, 0, 1, 14);
    CHECK(carrier_burst_log[1] >= 3);
    if (fails) return 1;
    puts("carrier burst: ok");
    return 0;
}
'''


def level_source():
    return (ROOT / "src/level.c").read_text(encoding="utf8")


def sliced(source, start, end):
    a = source.index(start)
    return source[a:source.index(end, a)]


class CarrierBurstWiring(unittest.TestCase):
    def test_combat_event_hands_the_burst_to_carrier_burst(self):
        source = level_source()
        body = re.search(r"^static void combat_event\(.*?^\}", source, re.M | re.S).group()
        self.assertIn("kind==GP_EVENT_CARRIER_BURST", body)
        self.assertIn("carrier_burst(id,pos,target)", body)
        burst = sliced(source, "static unsigned carrier_burst(", "static void combat_event(")
        self.assertIn("corpse_remove(&corpse_pool,cs)", burst)            # object_delete
        self.assertIn("row->encounter==CAMPAIGN_NONE || row->squad==CAMPAIGN_NONE", burst)   # actors.c:2897
        self.assertIn("gameplay_burst_form(&gameplay,offset,velocity)", burst)   # one placement draw per form
        self.assertNotIn("gameplay_spawn(", burst)                         # the gap: no runtime spawn row (docs/CAMPAIGN_RUNTIME.md "Carrier burst")

    def test_the_gap_is_written_down(self):
        docs = (ROOT / "docs/CAMPAIGN_RUNTIME.md").read_text(encoding="utf8")
        self.assertIn("Carrier burst", docs)
        self.assertIn("GP_EVENT_CARRIER_BURST", docs)


class CarrierBurstHarness(unittest.TestCase):
    def test_burst_over_gameplay_c_pop(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc not installed")
        source = level_source()
        harness = HARNESS % {
            "corpse_state": sliced(source, "static corpse_pool_t corpse_pool;", "/* The weapon overlay an actor shows"),
            "burst": sliced(source, "static unsigned carrier_burst_log[3];", "static void combat_event("),
        }
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "carrier_burst.c"
            exe = Path(tmp) / "carrier_burst.exe"
            src.write_text(harness, encoding="utf8")
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Wno-unused-function", "-Wno-unused-variable", "-Werror", "-Dmemalign(a,n)=malloc(n)",
                            "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/sh4zam/include"), str(src),
                            *[str(ROOT / "src" / name) for name in ("anim.c", "corpse.c", "gameplay.c", "weapon.c", "collision.c")],
                            str(ROOT / "third_party/sh4zam/source/sw/shz_xmtrx_sw.c"),
                            "-lm", "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True, cwd=ROOT)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("carrier burst: ok", run.stdout)


if __name__ == "__main__":
    unittest.main()
