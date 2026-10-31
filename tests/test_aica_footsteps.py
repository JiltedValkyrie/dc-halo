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


class AmbientLeavesHeadroom(unittest.TestCase):
    """P0 (b12: shield hits, melee hits, device + HUD sounds failed lazily, AICA 1769047 of 1769472 B): the gameplay ambience preloads only up to budget minus AICA_LAZY_HEADROOM"""

    def test_wiring(self):
        sfx = (Path(__file__).resolve().parents[1] / "src" / "sfx.c").read_text(encoding="utf-8", errors="replace")
        self.assertIn("static int make_room(uint32_t bytes, uint32_t headroom) {", sfx)
        self.assertIn("if (!make_room(e->size, 0)) {", sfx)            # a lazy load never gives up the headroom
        self.assertIn("if (!make_room(need, preload_headroom)) {", sfx)   # the preloads do
        self.assertIn("#define AICA_LAZY_HEADROOM (128u * 1024u)", LEVEL)
        at = LEVEL.index("sfx_set_preload_headroom(AICA_LAZY_HEADROOM);")
        self.assertLess(at, LEVEL.index("ambient_init(name, map_file(\"sfx/ambient.bin\"), cluster_at);"))
        self.assertIn("sfx_set_preload_headroom(0);", LEVEL[at:at + 400])


if __name__ == "__main__":
    unittest.main()
