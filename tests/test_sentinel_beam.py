"""The sentinel's beam (Halo: DCE port of OpenCE's characters\\sentinel\\beam projectile and contrail; src/sentinel_beam.h, gameplay.c actor_shoot,
level.c draw_sentinel_beams / combat_event). Numbers are host tested in C (tests/sentinel_beam_test.c); the glue is pinned as source text; the tag names and
numbers the header cites are checked against the c40 / d40 tags when the cache is there. Run: python -m unittest tests.test_sentinel_beam"""
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))


def read(rel):
    return (ROOT / rel).read_text(encoding="utf8").replace("\r\n", "\n")


class Numbers(unittest.TestCase):
    def test_c_header(self):
        cc = shutil.which("gcc")
        if not cc:
            self.skipTest("no gcc")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "sentinel_beam_test.exe"
            build = subprocess.run([cc, "-std=gnu17", "-O2", "-ffast-math", "-Wall", "-Wextra", "-Werror", "-I" + str(ROOT / "src"), "-I" + str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/sentinel_beam_test.c"), "-lm", "-o", str(exe)],
                                   capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("sentinel_beam_test: ok", run.stdout)

    def test_slots_cover_every_actor(self):
        header = read("src/gameplay.h")
        beam = read("src/sentinel_beam.h")
        n = int(header.split("#define GP_MAX_ACTORS ")[1].split()[0])
        self.assertGreaterEqual(int(beam.split("#define SBM_SLOTS ")[1].split()[0]), n)   # one beam an actor slot (level.c indexes by the slot)
        self.assertIn("_Static_assert(SBM_SLOTS >= GP_MAX_ACTORS,", read("src/level.c"))     # and the build breaks if GP_MAX_ACTORS outgrows it

    def test_header_cites_the_tags(self):
        beam = read("src/sentinel_beam.h")
        for name in ("characters\\sentinel\\sentinel", "characters\\sentinel\\beam", "characters\\sentinel\\bitmaps\\sentinel contrail", "0.095", "0.002", "1500", "0.2 s"):
            self.assertIn(name, beam)


class Wiring(unittest.TestCase):
    level = read("src/level.c")
    gameplay = read("src/gameplay.c")

    def test_gameplay_emits_the_beam_end(self):
        shoot = self.gameplay[self.gameplay.index("gameplay_hitscan_def(g, t->projectile_def, from, dir, slot, world, &shot);"):]
        shoot = shoot[:shoot.index("} else if (bolt) {")]
        self.assertIn("a->kind == GP_SENTINEL_K", shoot)                                  # only the sentinel's shot
        self.assertIn("shot.hit_world || shot.bodies", shoot)                             # it ends on the first wall or body ...
        self.assertIn("pd->max_range", shoot)                                             # ... else at the projectile's range
        self.assertIn("emit(g, world, a->kind == GP_SENTINEL_K ? GP_EVENT_ACTOR_BEAM : GP_EVENT_SNIPER_TRAIL, a->id, from, end);", shoot)   # the sentinel's beam; the sniper keeps its trail
        header = read("src/gameplay.h")
        self.assertIn("GP_EVENT_ACTOR_BEAM = 131072", header)
        events = header[header.index("GP_EVENT_VEHICLE_DEATH = 65536"):header.index("GP_EVENT_ACTOR_BEAM = 131072")]
        self.assertNotIn("131072", events)                                                # a bit of its own

    def test_no_pistol_shot_for_a_sentinel(self):
        shot = self.level[self.level.index("static void combat_event("):]
        first = shot.index("if(ga->kind==GP_SENTINEL_K) { actor_fire_start(i,&gameplay.actors[i]);return; }")
        fallback = shot.index("sound=weapon_trigger(WPN_PISTOL,0)")
        flash = shot.index("fx_enemy_flash", fallback)
        self.assertLess(fallback, first)       # the pistol lookup is only a default ...
        self.assertLess(first, flash)          # ... and a sentinel returns before the flash and before any sound plays
        self.assertIn("firing effect none", shot)   # the OpenCE reason is in the comment

    def test_beam_event_fills_the_pool(self):
        body = self.level[self.level.index("static void combat_event("):]
        body = body[:body.index("GP_EVENT_ACTOR_SHOT")]
        self.assertIn("kind==GP_EVENT_ACTOR_BEAM", body)
        self.assertIn("sbm_add(&sentinel_beams,i,pos,target,gameplay.tick)", body)
        self.assertIn("gameplay.actors[i].id==id", body)       # by the actor's id, as the other events are

    def test_draw(self):
        a = self.level.index("static void draw_sentinel_beams(void) {")
        fn = self.level[a:self.level.index("\n}", a)]   # the function only (#177: vtail_streaks sits further down with its own draw_streak)
        self.assertIn("verts_left <= SBM_VERTS || (!walk_mode && !cinema_mode)", fn)   # a budget guard; the campaign draws it too, cutscenes use their own fx
        self.assertEqual(fn.count("draw_streak(FX_SHEET_FLASH, 1,"), 2)               # additive body + core: 8 vertices a beam
        self.assertIn("streak_min_px = SBM_MIN_PX", fn)
        self.assertIn("streak_min_px = old_min;", fn)
        self.assertIn("sbm_age(pool, i, now)", fn)
        self.assertIn("cinema_mode ? &scene_beams : &sentinel_beams", fn)   # a baked scene has its own pool
        self.assertEqual(self.level.count("draw_sentinel_beams()"), 1)             # one call
        self.assertEqual(self.level.count("sbm_clear(&sentinel_beams);"), 1)       # cleared with the effect pool of a new run
        call = self.level.index("PROFILE_JOB(FP_FX, FX_TIMED(2, draw_sentinel_beams()));")
        beacons = self.level.index("FX_TIMED(2, draw_loot_beacons()));")
        fx = self.level.index("PROFILE_JOB(FP_FX, FX_TIMED(1, draw_fx()));")
        # the order is the rule (ahead of the particle pool, before the loot beacons), not a byte distance: #153 put draw_flood_pop between (547 -> 680 B, same order)
        self.assertTrue(call < fx < beacons and fx - call < 300, "drawn just before the particle pool (draw_fx), ahead of the loot beacons")

    def test_tuning_untouched(self):
        sentinel = read("src/firefight_sentinel.h")
        self.assertNotIn("GP_EVENT_ACTOR_BEAM", sentinel)   # session 88's tuning file is not part of this change


def tags_available():
    try:
        import halotags as ht
        for name in ("c40", "d40"):
            ht.load_map(name)
        return True
    except (Exception, SystemExit):   # halotags exits when the game image is not configured
        return False


@unittest.skipUnless(tags_available(), "cache tags of c40 / d40 not available")
class OpenCETags(unittest.TestCase):
    """The header cites these tags and numbers (read from c40 and d40)."""

    def test_beam_tags(self):
        import halotags as ht
        for name in ("c40", "d40"):
            m = ht.load_map(name)
            by_path = {(t.cls, t.path): t for t in m.tags}
            weap = by_path[("weap", "characters\\sentinel\\sentinel")]
            proj = by_path[("proj", "characters\\sentinel\\beam")]
            cont = by_path[("cont", "characters\\sentinel\\beam")]
            self.assertIn(("jpt!", "characters\\sentinel\\beam"), by_path)
            self.assertIsNotNone(weap)
            self.assertAlmostEqual(proj.node["initial velocity"], 40.0, places=3)     # past its range inside one tick: a hitscan
            self.assertAlmostEqual(proj.node["final velocity"], 40.0, places=3)
            self.assertAlmostEqual(proj.node["maximum range"], 30.0, places=3)
            self.assertAlmostEqual(cont.node["point generation rate"], 1500.0, places=1)
            states = list(cont.node["point states"])
            self.assertEqual(len(states), 2)
            self.assertAlmostEqual(states[0]["width"], 0.095, places=4)               # sentinel_beam.h SBM_WIDTH
            self.assertAlmostEqual(states[1]["width"], 0.002, places=4)               # SBM_END_WIDTH
            self.assertAlmostEqual(states[0]["transition duration"][0], 0.2, places=4)   # SBM_LIFE_TICKS / 30


if __name__ == "__main__":
    unittest.main()
