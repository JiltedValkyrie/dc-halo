"""F-DEBUG-START-POINTS (Lead 2026-11-07, issue #8; DEPARTURE: developer tool, OpenCE has no start point list): a dev image's LEVEL SELECT has START POINT again, a
release image's rows are as her 2026-11-03 order left them (menu_test.c drives both). A dev TELEPORT during a10's cryo opening ends the opening, as a section start counts it.
src/level.c cannot be built on the host: source pins; campaign_end_opening is pinned on its body."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(path):
    return (ROOT / path).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def body(text, signature):
    start = text.index(signature)
    return text[start:text.index("\n}\n", start)]


class DebugStartPoints(unittest.TestCase):
    def test_row_is_dev_only(self):
        menu = read("src/menu.c")
        self.assertIn("const int dev=menu_dev_image!=0;", menu)
        self.assertIn("int rows=(m->campaign_active?6:3)+dev;", menu)
        draw = read("src/menu_draw.c")
        self.assertIn('label = i == section_row ? /* LANG DEV BEGIN */ "START POINT"', draw)
        self.assertIn("const int at = dev && i > section_row ? i - 1 : i;", draw)   # ABANDON TO TITLE moves under it

    def test_start_uses_the_level_select_path(self):
        level = read("src/level.c")
        begin = body(level, "static int campaign_begin_state(unsigned difficulty) {")
        self.assertIn("campaign_start_point(&campaign,map_start_bsp(map_current(),(unsigned)start_section))", begin)   # the BSP's __start_<bsp>, state.bsp: the level loads it
        self.assertIn('printf("START POINT: %u of %u, BSP %u %s\\n"', begin)
        self.assertIn("level_set_start_section(menu.start_section);", read("src/main.c"))

    def test_teleport_ends_the_a10_opening(self):
        level = read("src/level.c")
        tele = body(level, "static void debug_teleport_frame(void) {")
        self.assertLess(tele.index("if (!menu_dev_image || mp_mode"), tele.index("campaign_end_opening(&campaign)"))   # dev images only, never in a match
        for reset in ("hud_game_screen_reset();", "hud_hide = 0;", "player_input_off = player_suspended = 0;", "cryo_choreo_reset();"):
            self.assertIn(reset, tele[tele.index("campaign_end_opening"):])
        end = body(read("src/campaign.c"), "int campaign_end_opening(campaign_t *c) {")
        self.assertIn("CAMPAIGN_FLAG_A10_STAGES", end)   # a10 packages only
        self.assertIn('finish_track(c, "dc_opening"); wake_track(c, "x10_post");', end)   # the same two steps as campaign_begin_at

    def test_docs(self):
        self.assertIn("Debug Mode only (the title code; testers, 2026-11-07): START POINT is back", read("docs/CONTROLS.md"))
        self.assertIn("| F-DEBUG-START-POINTS |", read("docs/plans/FEATURE_GAPS.md"))


if __name__ == "__main__":
    unittest.main()
