"""FRAME FAR (her ruling 2026-10-28): while frames run past two vblanks, non-hero characters (enemies and allies) take their far geometry, the furthest
first, with hysteresis. Source pins for the rule, its exclusions and its wiring into draw_models."""
import re
import unittest
from pathlib import Path

LEVEL = (Path(__file__).resolve().parents[1] / "src" / "level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def body(sig):
    start = LEVEL.index(sig)
    return LEVEL[start:LEVEL.index("\n}\n", start)]


class FrameFarTests(unittest.TestCase):
    def test_thresholds(self):
        slow = int(re.search(r"#define FRAME_FAR_SLOW_US (\d+)u", LEVEL).group(1))
        fast = int(re.search(r"#define FRAME_FAR_FAST_US (\d+)u", LEVEL).group(1))
        self.assertGreater(slow, 33334)   # past two vblanks: under 30 fps
        self.assertLess(fast, slow)       # a band between the two: no flip-flop

    def test_exclusions(self):
        rule = body("static inline int frame_far_eligible(")
        for term in ("!cinema_mode", "!cinematic_on", "!gallery_on", "m->character", "!m->hero", "!m->chief", "!m->cortana", "!pl->vehicle", "!pl->seated",
                     "!pl->bot", "player_foot_placement"):
            self.assertIn(term, rule)

    def test_furthest_first_and_ramp(self):
        frame = body("static void frame_far_frame(void) {")
        self.assertIn("frame_far_n += 2", frame)
        self.assertIn("FRAME_FAR_CALM", frame)
        self.assertIn("frame_far_d2 = frame_far_list[frame_far_n - 1]", frame)
        self.assertIn("x < y ? 1 : x > y ? -1 : 0", LEVEL)   # sorted furthest first

    def test_wired_into_draw_models(self):
        draw = body("static void draw_models(int translucent) {")
        self.assertIn("if (!translucent) frame_far_note(m, pl, dist2);", draw)
        self.assertIn("if (!translucent) frame_far_frame();", draw)
        self.assertIn("if (mode == IMPOSTOR_DRAW_NEAR && frame_far(m, pl, dist2))", draw)

    def test_gated_by_object_detail_dynamic(self):
        """User 2026-10-28: FRAME FAR runs only with OBJECT DETAIL DYNAMIC (menu value 0, the Balanced tier's models); every other value runs without it."""
        self.assertTrue(body("static inline int frame_far_eligible(").lstrip().split("return", 1)[1].lstrip().startswith("frame_far_on &&"))
        self.assertIn("if (!frame_far_on) { frame_far_n = frame_far_calm = frame_far_seen = 0; frame_far_d2 = 1e30f; frame_far_arms_low = 0; return; }", body("static void frame_far_frame(void) {"))
        apply = body("static void video_apply_options(const video_t *video) {")
        self.assertIn("frame_far_on = video && video->object_detail == VIDEO_OBJECT_DYNAMIC;", apply)
        # the tier the engine reads is never the menu value: DYNAMIC -> Balanced tier, 1..4 -> 0..3 (menu.h video_object_tier)
        self.assertIn("object_detail = &impostor_detail_levels[video_object_tier(video ? video->object_detail : -1)];", apply)
        self.assertIn("hero_tier = (unsigned)(object_detail - impostor_detail_levels);", apply)
        menu_h = (Path(__file__).resolve().parents[1] / "src" / "menu.h").read_text(encoding="utf-8")
        self.assertIn("#define VIDEO_OBJECT_DYNAMIC 0", menu_h)
        self.assertIn("if (object_detail == VIDEO_OBJECT_DYNAMIC) return VIDEO_DETAIL_BALANCED;", menu_h)

    def test_verbose_row(self):
        frame = body("static void frame_far_frame(void) {")
        self.assertIn('printf("FRAME FAR %u of %u characters far%s\\n", frame_far_n, frame_far_seen, frame_far_arms_low ? ", arms low" : "");', frame)
        self.assertIn("show_stats >= 2", frame)

    def test_arms_drop_last_recover_first(self):
        """User 2026-10-28: the first person arms follow DYNAMIC too: Halo's lod0 hands once every character in view is far and frames are still slow;
        back first. Never when the arms were not drawn (zoom, cutscene, seat, third person)."""
        frame = body("static void frame_far_frame(void) {")
        self.assertIn("if (frame_far_n >= frame_far_seen && fp_arms_drawn) frame_far_arms_low = 1;", frame)
        self.assertIn("else frame_far_n += 2;", frame)
        self.assertIn("(frame_far_n || frame_far_arms_low) && ++frame_far_calm >= FRAME_FAR_CALM", frame)
        self.assertLess(frame.index("if (frame_far_arms_low) frame_far_arms_low = 0;"), frame.index("else frame_far_n--;"))   # arms recover before a character
        self.assertIn("if (!fp_arms_drawn) frame_far_arms_low = 0;", frame)
        view = body("static void draw_viewmodel(int translucent) {")
        self.assertIn("fp_arms_tier = frame_far_arms_low ? MODEL_TIER_PERFORMANCE : hero_tier;", view)   # latched on the opaque pass
        self.assertIn("draw_tier = fp_arms_tier;", view)
        self.assertIn("if (!translucent) fp_arms_drawn = 1;", view)
        self.assertLess(view.index("return;   /* seated"), view.index("fp_arms_drawn = 1"))   # past every early return
        self.assertIn("draw_tier = fp_arms_tier;   /* the geometry the opaque pass drew */", body("static void draw_hero_detail(void) {"))
        # nothing about the arms in the character rule: the Chief body, Cortana and vehicles stay excluded
        self.assertNotIn("armsmodel", body("static inline int frame_far_eligible("))


if __name__ == "__main__":
    unittest.main()
