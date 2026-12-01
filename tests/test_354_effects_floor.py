"""#354 (her order 2026-11-14): in a multiplayer match and in FIREFIGHT every non-light Effects value takes the Performance row's value, from one gate (level.c video_live), on a stack copy:
the saved settings are never written, the campaign gets its own video_t, dynamic lights keep the player's setting."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8").replace(chr(13) + chr(10), chr(10))


def body(text, head):
    at = text[text.index(head):]
    return at[:at.index("\n}\n")]


class EffectsFloor(unittest.TestCase):
    def setUp(self):
        self.level = read("src/level.c")
        self.gate = body(self.level, "static const video_t *video_live(video_t *dst, const video_t *src) {")

    def test_forced_in_matches_and_firefight_only(self):
        self.assertIn("if (!src || !(DCE_MULTIPLAYER || firefight_mode)) return src;", self.gate)

    def test_forced_values(self):
        for line in ("dst->particles = p->particles; dst->vehicle_particles = p->vehicle_particles; dst->shader_water = p->shader_water;",
                     "dst->crt_filter = VIDEO_CRT_OFF; dst->eye_adapt = 0;",
                     "dst->fx_bloom_on = dst->fx_rays_on = 0; dst->fx_vig = dst->fx_grain = 0;"):
            self.assertIn(line, self.gate)
        self.assertIn("&video_presets[VIDEO_PRESET_PERFORMANCE]", self.gate)

    def test_lights_and_saved_settings_untouched(self):
        for name in ("object_lighting", "flash_objects", "weapon_shake"):
            self.assertNotIn("dst->" + name, self.gate)
        # b27 (her standing rule 2026-11-30): a match and FIREFIGHT always draw the foot cones; the gate sets that on the LIVE copy only (dst), the saved value is never written
        self.assertEqual(self.gate.count("dst->object_shadows"), 1)
        self.assertIn("dst->object_shadows = VIDEO_SHADOW_FAIRY;", self.gate)
        self.assertIn("*dst = *src;", self.gate)
        self.assertNotRegex(self.gate, r"src->\w+\s*=[^=]")

    def test_every_mode_reader_goes_through_the_gate(self):
        apply = body(self.level, "static void video_apply_options(const video_t *video) {")
        self.assertIn("video = video_live(&live, video);", apply.split("crt_filter_set")[0])
        self.assertIn("video_preset_of(saved) == VIDEO_PRESET_PERFORMANCE", apply)
        # the preset readers use `saved`; the ONE reader of the live copy is the player's fire floor quad: FIREFIGHT's forced Performance column draws it (her ruling 2026-11-23, #470; the byte is 1 on Performance, Balanced and a custom mix)
        live_reads = [l for l in apply.splitlines() if "video_preset_of(video)" in l]
        self.assertEqual(len(live_reads), 1, live_reads)
        self.assertIn("muzzle_floor_on = muzzle_floor_by_preset[video_preset_of(video)];", live_reads[0])
        start = body(self.level, "static void level_pvr_start(const video_t *video) {")
        self.assertIn("video = video_live(&live, video);", start.split("loading_forget_text_sheet")[1])
        self.assertIn("const video_t *v = video_live(&live, saved);", body(self.level, "static int pvr_mode_matches(const video_t *saved) {"))


if __name__ == "__main__":
    unittest.main()
