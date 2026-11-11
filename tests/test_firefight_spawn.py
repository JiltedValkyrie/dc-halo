"""SPAWN ROTATION (Halo: DCE DEPARTURE, FIREFIGHT / OUTPOST only; her boot 2026-10-25, item 3: "Enemies spawn in the same spot and can easily camp them with someone in turret sometimes"):
src/firefight_spawn.h picks each unit's spot (out of sight of the player, the bots and a manned gun, away from them and the vehicles, not a recent spot, rotating); tests/firefight_spawn_test.c
runs the rules; this file pins the level wiring (every arena, the watchers) and that the campaign's spawns do not use it."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(path):
    return (ROOT / path).read_text(encoding="utf-8").replace("\r\n", "\n")


def body(text, signature):
    start = text.index(signature)
    return text[start:text.index("\n}\n", start)]


class Host(unittest.TestCase):
    def test_rules(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("needs a compiler")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/sh4zam/include"), "-I", str(ROOT / "third_party/sh4der-core/include"), "-I", str(ROOT / "third_party/sh4dow-dc/include"),
                            str(ROOT / "tests/firefight_spawn_test.c"), "-lm", "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(out.returncode, 0, out.stdout)
        self.assertIn("firefight_spawn_test: ok", out.stdout)


class Wiring(unittest.TestCase):
    def test_every_arena_every_unit(self):
        level = read("src/level.c")
        tick = body(level, "static void firefight_tick(float dt, int accept, int back) {")
        self.assertIn("for (unsigned i = 0; i < n; i++) firefight_spawn_spot(&orders[i], where);", tick)
        self.assertNotIn("firefight_bsp_spawn_spot", level)
        fn = body(level, "static void firefight_spawn_spot(ff_order_t *o, const float player[2]) {")
        for needle in ("if (a && a->spawn_count) {",                                  # a BSP arena: its baked spots
                       "n = ffsp_ring(ff_origin_x(&ff_world), ff_origin_y(&ff_world), ff.dir.spawn_r, ff.dir.seed, ff.spawn_n, spot);",   # the plane: the spawn circle
                       "if (!gameplay.player.dead) {",                               # the player watches
                       "if (b->state != FFA_ALIVE || b->actor < 0 || b->actor >= GP_MAX_ACTORS) continue;",   # every live bot watches
                       "p->all_round = v->gunner >= 0 || l2 <= 1e-6f;",               # a manned turret sees all round
                       "veh[nv][0] = v->com[0]; veh[nv][1] = v->com[1]; nv++;",       # no unit on top of a vehicle
                       "a ? firefight_spawn_sight : NULL"):                           # the level's vision trace on a BSP arena
            self.assertIn(needle, fn, needle)
        self.assertIn("ffsp_recent_t spawn_recent; uint32_t spawn_n;", level)   # reset with ff (memset at the run's start)

    def test_firefight_only(self):
        """The picker is reached from firefight_tick alone: the campaign's encounters keep their own squad spawn points."""
        level = read("src/level.c")
        self.assertEqual(level.count("firefight_spawn_spot("), 3)   # its definition, the call in firefight_tick and firefight_lost_tick's (a LOST unit of the last wave moved out of sight)
        self.assertEqual(level.count("ffsp_pick("), 1)


if __name__ == "__main__":
    unittest.main()
