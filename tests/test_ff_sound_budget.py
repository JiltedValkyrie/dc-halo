"""FIREFIGHT's sound budget: the material responses keep 2 permutations of each sound (Halo: DCE DEPARTURE; src/sfx.c sfx_preload_n, level.c FF_RESPONSE_PERMS;
docs/plans/FIREFIGHT.md "Sound budget"). The campaign loads every permutation as before. level.c cannot be built on the host: its glue is pinned as source text.
Run: python -m unittest tests.test_ff_sound_budget"""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class Wiring(unittest.TestCase):
    level = (ROOT / "src/level.c").read_text(encoding="utf8").replace("\r\n", "\n")
    sfx = (ROOT / "src/sfx.c").read_text(encoding="utf8").replace("\r\n", "\n")

    def test_sfx_preload_is_the_uncapped_one(self):
        self.assertIn("int sfx_preload(uint32_t tag_index) {\n    return sfx_preload_n(tag_index, ~0u);\n}", self.sfx)   # every campaign caller keeps all the permutations
        self.assertIn("for (uint32_t i = 0; i < t->count && (uint32_t)loaded < max_permutations; i++) {", self.sfx)

    def test_only_the_responses_are_capped_and_only_in_firefight(self):
        self.assertIn("#define FF_RESPONSE_PERMS 2u", self.level)
        macro = self.level[self.level.index("#define PRELOAD_RESPONSE(t_)"):self.level.index("#undef PRELOAD_RESPONSE")]
        self.assertIn("if (firefight_mode) preload_sound_n(t__, FF_RESPONSE_PERMS); else preload_sound(t__);", macro)
        self.assertIn("PRELOAD_RESPONSE(rs[i].default_sound); PRELOAD_RESPONSE(rs[i].potential_sound); PRELOAD_RESPONSE(rs[i].detonation_sound);", macro)
        self.assertEqual(self.level.count("preload_sound_n(t__, FF_RESPONSE_PERMS)"), 1)   # no other sound is capped
        self.assertIn("PRELOAD_ONCE(pd[i].detonation_sound);", self.level)            # projectiles, grenades, weapons keep every permutation


if __name__ == "__main__":
    unittest.main()
