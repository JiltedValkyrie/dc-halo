"""FIREFIGHT's sound budget: the material responses keep 2 permutations of each sound (Halo: DCE DEPARTURE; src/sfx.c sfx_preload_n, level.c FF_RESPONSE_PERMS;
docs/archive/firefight/FIREFIGHT.md "Sound budget"). The campaign loads every permutation as before. level.c cannot be built on the host: its glue is pinned as source text.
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
        self.assertIn("if (firefight_mode) preload_sound_n(t__, FF_RESPONSE_PERMS);", macro)
        self.assertIn("else { preload_sound_n(t__, 1); if (aica_variety_n<AICA_VARIETY_MAX) aica_variety[aica_variety_n++]=t__; }", macro)   # AICA tiers: the campaign pins one, the rest come after the ambience
        self.assertIn("for (unsigned i = 0; i < aica_variety_n && (!vcap || sfx_resident_bytes() - aica_first < vcap); i++) {", self.level)
        self.assertIn("PRELOAD_RESPONSE(rs[i].default_sound); PRELOAD_RESPONSE(rs[i].potential_sound); PRELOAD_RESPONSE(rs[i].detonation_sound);", macro)
        self.assertEqual(self.level.count("preload_sound_n(t__, FF_RESPONSE_PERMS)"), 1)   # no other sound is capped
        self.assertIn("PRELOAD_ONCE(pd[i].detonation_sound);", self.level)            # projectiles, grenades, weapons keep every permutation

    def test_firefight_footsteps_load_only_the_floor_surfaces(self):
        self.assertIn("#define FF_FOOT_PERMS 2u", self.level)
        self.assertIn("mask = 1u << 2 | (water_set.region_count ? 1u << 28 : 0u);", self.level)   # stone (the FIREFIGHT floor's material) and water where the host has it
        self.assertIn("const int tags = footstep_preload_surfaces(mask, FF_FOOT_PERMS);", self.level)
        self.assertIn("footstep_preload_surfaces(0xFFFFFFFFu, GAMEPLAY_FOOT_PERMS);", self.level)   # the campaign gameplay keeps one permutation of every footstep (F113); the cutscenes still read the whole block
        foot = (ROOT / "src/footstep.c").read_text(encoding="utf8")
        self.assertIn("if (sfx_preload_n(tag, permutations) > 0) loaded++;", foot)


if __name__ == "__main__":
    unittest.main()
