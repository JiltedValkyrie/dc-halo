"""A command list shoot atom as a scene weapon burst (d40 sentinels_fire, 4 rows; not a10, frozen). OpenCE ai/action_obey.c:2139-2152: shoot sets shoot_target (the list point) and
shoot_burst_length (parameter1 seconds); the sentinel's weapon (the sentinel weapon tag, 30 rounds / s, no firing effect) fires its beam projectile from the unit's `primary trigger`
marker (node 20 of the sentinel model). src/cinematic.c OP_FIRE (41) -> CINEMATIC_FIRE; level.c cinematic_fire_beams draws one ribbon a tick with the gameplay beam (src/sentinel_beam.h)."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(name):
    return (ROOT / name).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


class SceneFire(unittest.TestCase):
    def test_compiler(self):
        bc = read("tools/assets/build_cinematics.py")
        self.assertIn("FIRE = 41", bc)
        self.assertIn("def command_list_fire(self, index, number):", bc)
        self.assertIn('MAP != "a10"', bc[bc.index("fire = self.command_list_fire"):bc.index("fire = self.command_list_fire") + 250])
        self.assertIn('"primary trigger"', bc)

    def test_runtime(self):
        c = read("src/cinematic.c")
        self.assertIn("OP_FIRE = 41", c)
        self.assertIn("CINEMATIC_FIRE", c)
        self.assertIn("e->aux > 3600", c)
        lv = read("src/level.c")
        self.assertIn("static void cinematic_fire_beams(", lv)
        self.assertIn("sbm_add(&scene_beams, (int)n, result.elem + 9, f->target, tick);", lv)
        self.assertIn("cinema_mode ? &scene_beams : &sentinel_beams", lv)   # the same drawer serves gameplay and a scene
        self.assertIn("sentinel_beams", lv[lv.index("GP_EVENT_ACTOR_BEAM) {"):lv.index("GP_EVENT_ACTOR_BEAM) {") + 400])   # gameplay's own pool is untouched

    def test_census_rows_are_played(self):
        found = 0
        for f in sorted((ROOT / "docs/cutscenes").glob("d40_*.md")):
            for line in f.read_text(encoding="utf-8").splitlines():
                if "`(ai_command_list_by_unit " in line and line.rstrip().find("_fire)`") > 0:
                    found += 1
                    self.assertNotIn("| MISSING |", line, line)
                    self.assertIn("| FIRE |", line)
        self.assertGreaterEqual(found, 4)


if __name__ == "__main__":
    unittest.main()
