"""F-PROBE-MEMO (DEPARTURE, performance, Lead's ruling B 2026-11-15): the AI's sync body probe answers again from a per-actor memo for a few ticks; the PROBE row reports the split
once a load. Source pins over src/level.c (the probe lives in the level; the walk itself is tests/test_actor_mover.py and tests/test_bipmove.py)."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def body(start, end):
    return LEVEL[LEVEL.index(start):LEVEL.index(end)]


class ProbeMemoTests(unittest.TestCase):
    def test_memo_is_small_and_campaign_only(self):
        self.assertIn("#define PROBE_MEMO_TICKS 6u", LEVEL)
        self.assertIn("#define PROBE_MEMO_WAYS 2", LEVEL)
        self.assertIn("typedef struct { uint32_t id; uint16_t tick; int16_t k[5]; float reach; } probe_memo_t;", LEVEL)   # 20 B: 32 x 2 x 20 = 1,280 B bss
        self.assertIn("static probe_memo_t probe_memo[GP_MAX_ACTORS][PROBE_MEMO_WAYS];", LEVEL)
        memo = body("#define PROBE_MEMO_TICKS 6u", "static float ai_body_trace_for(")
        self.assertTrue(LEVEL[:LEVEL.index("#define PROBE_MEMO_TICKS 6u")].rstrip().endswith("#if !DCE_MULTIPLAYER"))   # the MULTIPLAYER build has no memo
        self.assertIn("#endif", memo)

    def test_lookup_before_the_walk_store_after(self):
        steer = body("static float ai_body_trace_for(void *user,const gameplay_actor_t *actor,const float a[3],const float b[3]) {", "static float ai_body_trace(void *user")
        look, walk, store = steer.index("probe_memo_key(a,b,mk);"), steer.index("bip_probe(&who,pos,delta,&reach);"), steer.index("e->reach=answer;")
        self.assertLess(look, walk)
        self.assertLess(walk, store)
        self.assertIn("e->id==who.id && (uint16_t)((uint16_t)gameplay.tick-e->tick)<PROBE_MEMO_TICKS && !memcmp(e->k,mk,sizeof mk)", steer)   # same actor, same walk, young enough
        self.assertLess(steer.index("{ probe_sync_hits++; return e->reach; }"), steer.index("uint64_t t0=timer_us_gettime64();", look))   # a hit costs no mover call and no PS_PROBE time
        self.assertEqual(steer.count("#if !DCE_MULTIPLAYER"), 2)

    def test_key_grid(self):
        key = body("static void probe_memo_key(const float a[3],const float b[3],int16_t k[5]) {", "static uint32_t probe_sync_walks")
        self.assertEqual(len(re.findall(r"\*4\.0f", key)), 4)   # from / to xy on a 1/4 wu grid
        self.assertEqual(len(re.findall(r"\*2\.0f", key)), 1)   # the start's z on a 1/2 wu grid

    def test_cleared_at_every_load(self):
        reset = body("static void aiq_reset(void) {   /* amove_load", "static int aiq_start(void *user,const gameplay_actor_t *actor,const float a[3],const float b[3],int caller) {")
        self.assertIn("memset(aiq,0,sizeof(aiq));", reset)
        self.assertIn("probe_memo_reset();", reset)
        self.assertIn("probe_memo[s][w].reach=-1.0f;", LEVEL)

    def test_probe_row_once_a_load(self):
        self.assertIn('printf("PROBE: sync %lu walked %lu ms worst %lu us, %lu from the memo; async %lu jobs %lu ms; flyer rays %lu\\n"', LEVEL)
        row = LEVEL.index('printf("PROBE: sync')
        self.assertLess(LEVEL.index('printf("LEVEL EXIT: %s status %d'), row)   # next to TRAVEL LOD / SWARM, after the LEVEL EXIT row
        self.assertIn("probe_sync_walks=probe_sync_hits=probe_sync_us=probe_sync_worst_us=probe_async_jobs=probe_async_us=probe_flyer_rays=0;", LEVEL)
        self.assertIn("probe_async_us+=(uint32_t)(t1-t0);probe_async_jobs+=(uint32_t)finished;", body("static void aiq_pump(void *user,int calls) {", "static float ai_body_trace_actor(void *user,const gameplay_actor_t *actor,const float a[3],const float b[3]) { return"))


if __name__ == "__main__":
    unittest.main()
