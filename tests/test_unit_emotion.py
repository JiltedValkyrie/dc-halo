"""hs unit_set_emotion as a per-actor overlay in baked scenes (not a10, frozen). OpenCE units.c:4051 unit_set_emotion sets unit.animation.emotion_index; units.c:11390-11420
unit_preprocess_node_orientations lays frame `emotion` of the stand seat's emotions clip (units.h _unit_seat_animation_emotions) over the pose, before the mouth aperture.
Checks the compiler, the DCMA spare word, the runtime op and the census (no MISSING row of the kind)."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(name):
    return (ROOT / name).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


class Emotion(unittest.TestCase):
    def test_compiler_runs_on_a10(self):   # a10 too (her order 2026-11-05)
        bc = read("tools/assets/build_cinematics.py")
        self.assertIn("EMOTION = 39", bc)
        self.assertIn('elif name == "unit_set_emotion":', bc)

    def test_mouth_blob_spare_word(self):
        ca = read("tools/assets/convert_anims.py")
        self.assertIn("def emotion_source_clip(antr):", ca)
        self.assertIn("emotion=bool(melee or A10_TRIM)", ca)   # a10 (trimmed bake) writes the spare word too; only --no-a10-trim keeps 0
        anim = read("src/anim.c")
        self.assertIn("int anim_emotion_find(", anim)
        self.assertIn("if (!word) return -1;", anim)

    def test_runtime_op_is_bounded(self):
        c = read("src/cinematic.c")
        self.assertIn("OP_EMOTION = 39", c)
        self.assertIn("e->aux >= 4096", c)
        self.assertIn("actor->emotion1 = (uint16_t)(e->aux + 1u);", c)
        lv = read("src/level.c")
        self.assertIn("emotion1 - 1 < anim_frame_count(", lv)
        pose = lv[lv.index("static void pose_placement_e(const model_t *m, const animator_t *a, int cinema_anim, float mouth_aperture, int emotion1, anim_mat_t skin[]) {"):]
        self.assertLess(pose.index("m->emotion_anim"), pose.index("m->mouth_anim"))   # units.c:11390-11450: the emotion, then the mouth   # only a frame the clip has (units.c:11413-11421)

    def test_census_has_no_missing_emotion_row(self):
        for f in sorted((ROOT / "docs/cutscenes").glob("*.md")):
            if f.name.startswith("a10_"):   # a10 is the frozen b10 bake: its rows stay MISSING
                continue
            for line in f.read_text(encoding="utf-8").splitlines():
                if "`(unit_set_emotion " in line:
                    self.assertNotIn("| MISSING |", line, (f.name, line))


if __name__ == "__main__":
    unittest.main()
