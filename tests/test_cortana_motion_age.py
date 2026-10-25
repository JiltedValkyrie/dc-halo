"""Cortana motion tuning end to end: the AGE byte reaches the springs (settings -> video_apply_options / the viewer's row -> jig_set_age -> jig_prepare -> body_tuning),
the hips take the upper pair's weight, and AGE 1 against AGE 99 is a visible difference in the game and in DREAMCAST MAGIC (tests/cortana_motion_age_test.c)."""
import re
import unittest
from test_depth_cues import ROOT, function, build_and_run


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


class AgeMovesTheBody(unittest.TestCase):
    def test_min_against_max_is_visible(self):
        out = build_and_run("cortana_motion_age_test.c", [])
        self.assertIn("cortana_motion_age_test: ok", out, out)

    def test_the_byte_reaches_the_springs(self):
        settings = read("src/settings.c")
        self.assertIn("out[SETTINGS_SIZE_V35] = (uint8_t)(m->video.age", settings)          # saved in its own byte (v38) ...
        self.assertIn("m->video.age = version >= 38 ? data[SETTINGS_SIZE_V35]", settings)    # ... and read back
        level = read("src/level.c")
        self.assertIn("jig_set_age(video ? video->age : JIG_AGE_DEFAULT);", function("video_apply_options"))   # live: every apply (pause resume, the menu)
        self.assertIn("gallery_age = vg.age;", level)                                        # the viewer starts at the player's AGE ...
        self.assertIn("jig_set_age(gallery_age);", level)                                    # ... and its own row is live
        prep = function("jig_prepare")
        self.assertIn("jig_params_t jp = jig_age_params(chest_age);", prep)
        self.assertIn("body_prepare(st,m,pl,skin,&jp,dist2);", prep)                         # the hips and the hair get the same AGE params as the chest
        body = function("body_prepare")
        self.assertIn("body_tuning(params)", body)                                           # one place, the one the host test calls
        self.assertNotIn("BODY_HIP_GAIN", body)
        self.assertNotIn("BODY_HAIR_GAIN", body)

    def test_same_weight_constants(self):
        h = read("src/body_motion.h")
        self.assertEqual(float(re.search(r"#define BODY_HIP_GAIN ([0-9.]+)f", h).group(1)), 1.0)
        self.assertEqual(float(re.search(r"#define BODY_HIP_LIMIT ([0-9.]+)f", h).group(1)), 1.0)
        self.assertIn("#define BODY_HIP_AXIS_X JIG_AXIS_GAIN_X", h)
        self.assertNotIn("BODY_HIP_SIDE", h)

    def test_secret_stays_out_of_public_docs(self):
        for doc in ("README.md", "docs/CONTROLS.md"):
            text = read(doc)
            self.assertNotIn("JIG_VIEWER_SCALE", text)
            self.assertNotIn("body_tuning", text)


if __name__ == "__main__":
    unittest.main()
