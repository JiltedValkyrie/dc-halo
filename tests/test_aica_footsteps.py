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
        self.assertIn("if (!make_room(e->size, preload_headroom)) {", sfx)   # AICA tiers: a per-tag preload of a later tier keeps the headroom too (no sound loads in play: every caller is a load)
        self.assertIn("if (!make_room(need, preload_headroom)) {", sfx)   # the preloads do
        self.assertIn("#define AICA_LAZY_HEADROOM (48u * 1024u)", LEVEL)   # b17 a30_a: a floor, not a tax (test_ambient_tiers)
        at = LEVEL.index("sfx_set_preload_headroom(mp_mode ? 0u : AICA_LAZY_HEADROOM);")   # F15.a: a match sets 0 (the ambience is its rule), gameplay the lazy headroom
        self.assertLess(at, LEVEL.index("ambient_init(name, map_file(\"sfx/ambient.bin\"), cluster_at);"))
        end = LEVEL.index("sfx_set_preload_headroom(0);\n        load_sound_row(\"variety/chatter\");", at)   # AICA tiers: the headroom spans the ambience (T3), the response variety and the chatter (T4), then ends (a30_a's early allies drop it for their own call, #53)
        self.assertLess(LEVEL.index("if (campaign_mode && aivox.loaded && !chatter_first) { sfx_set_preload_headroom(chatter_headroom_bytes()); aivox_prepare_chatter(&aivox); }", at), end)   # #53: c40 takes a 32 KB headroom for the T4 chatter
        self.assertLess(end - LEVEL.index("!chatter_first) { sfx_set_preload_headroom(chatter_headroom_bytes());", at), 140)   # both chatter calls (d40 early, #45) sit inside the headroom
        self.assertGreater(LEVEL.index("flood_sounds_preload(name, variety_cap_bytes() ? chatter_headroom_bytes() : AICA_LAZY_HEADROOM);", at), end)   # #111: the Flood sounds after the vehicle loops, their own headroom


if __name__ == "__main__":
    unittest.main()
