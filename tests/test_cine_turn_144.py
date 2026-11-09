"""#144 DEPARTURE (Lead call 2026-11-08; evidence: the Xbox c40 footage, Scholar's re-check of 215-240 s; OpenCE commits no facing at a user animation's end,
units.c:10491 unit_animation_set_state, bipeds.c:3653 a type 1 clip has no dyaw): a custom animation's net node 0 turn is committed to the idle of a finished
recorded path, so c40's Chief keeps facing the Monitor after c40-clip08-isittrue instead of turning back. The runtime record is run by tests/cinematic_test.c
"turn" (tests/test_cinematic.py turn_fixture)."""
import math
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))


def read(name):
    return (ROOT / name).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


class Wiring(unittest.TestCase):
    def test_bake_writes_the_turn(self):
        src = read("tools/assets/build_cinematics.py")
        self.assertIn("ANIMATION_TURN_MIN = math.radians(30.0)", src)
        self.assertIn("turn = self.animations.net_turn(graph, animation, start)", src)
        self.assertIn("values = tuple(values) + (0.0,) * (5 - len(values)) + (round(turn, 6),)", src)
        self.assertIn("def net_turn(self, graph, name, start=0):", read("tools/assets/cinematic_anims.py"))

    def test_runtime_commits_only_on_a_finished_path(self):
        c = read("src/cinematic.c")
        self.assertIn("actor->animation_turn = e->aux != UINT32_MAX ? (int16_t)(e->value[5] * CINEMATIC_TURN_SCALE) : 0;", c)
        self.assertIn("a->animation_end - a->path_start >= (float)(paths[a->path].samples - 1) && a->animation_turn != 0) {", c)
        self.assertIn("if (turn > 25736) turn -= 51472; else if (turn < -25736) turn += 51472;", c)
        self.assertIn("a->yaw = yaw0 + delta * fraction + (float)a->path_turn * (1.0f / CINEMATIC_TURN_SCALE);", c)
        self.assertIn("!(e->value[5] >= -3.5f && e->value[5] <= 3.5f)", c)
        h = read("src/cinematic.h")   # Parity gate: both int16 in existing padding (after variant, after path): cinematic_actor_t keeps its size
        self.assertIn("#define CINEMATIC_TURN_SCALE 8192.0f", h)
        self.assertIn("int16_t variant;         /* scenario desired permutation (OpenCE object variant_number); 0 none */\n    int16_t animation_turn;", h)
        self.assertIn("int16_t path;            /* index of the baked path, -1 none */\n    int16_t path_turn;", h)
        self.assertNotIn("float animation_turn", h)


class RealClip(unittest.TestCase):
    def test_clip08_turns_the_body_to_the_monitor(self):
        root = ROOT / "assets_build" / "c40"
        if not (root / "tags.pak").exists():
            self.skipTest("c40 not built")
        try:
            from cinematic_anims import Catalog
            import json
            rows = json.loads((root / "campaign" / "cinematic_anims.json").read_text(encoding="utf-8"))
            clip = next(c for r in rows for c in r["clips"] if c["name"] == "c40-clip08-isittrue")
            turn = Catalog(root, "c40").net_turn(clip["graph"], clip["name"])
        except (StopIteration, OSError, KeyError, ValueError) as e:
            self.skipTest(f"c40 data: {e}")
        self.assertAlmostEqual(math.degrees(turn), -165.0, delta=1.0)   # -89 deg (the recording's end) - 165 = +106 deg, to the Monitor


if __name__ == "__main__":
    unittest.main()
