"""P0 b12 AICA: gameplay footsteps keep one permutation of every sound (the whole block was 174 KB on a30a), so the enemy voice blocks load before the ambience."""
import unittest
from pathlib import Path

LEVEL = (Path(__file__).resolve().parents[1] / "src" / "level.c").read_text(encoding="utf-8", errors="replace")


class AicaFootsteps(unittest.TestCase):
    def test_gameplay_footsteps_are_one_permutation(self):
        self.assertIn("#define GAMEPLAY_FOOT_PERMS 1u", LEVEL)
        self.assertIn("footstep_preload_surfaces(0xFFFFFFFFu, GAMEPLAY_FOOT_PERMS)", LEVEL)

    def test_the_cutscene_footsteps_are_unchanged(self):
        self.assertIn('footstep_preload_or_some("cutscene")', LEVEL)
        self.assertIn('footstep_preload_or_some("cutscene area")', LEVEL)

    def test_voices_load_before_the_ambience(self):
        self.assertLess(LEVEL.index("Loading voices"), LEVEL.index("Loading ambient sound"))


if __name__ == "__main__":
    unittest.main()
