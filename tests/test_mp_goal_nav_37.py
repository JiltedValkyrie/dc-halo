"""F15.mode9 goal waypoints (Lead call 2026-12-03, no departure): the match's goals are the HUD frame's nav points, drawn by the campaign's own hud_nav_render with the blue
hud_waypoints sprite. The flat gold triangle is gone. MP ELF only (campaign: 0 B)."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")
HUD = (ROOT / "src" / "hud_game.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def body(sig, text=LEVEL):
    at = text.index(sig)
    return text[at:text.index("\n}\n", at)]


class GoalNav(unittest.TestCase):
    def test_gold_triangle_is_gone(self):
        draw = body("static void mp_markers_draw(void) {")
        self.assertNotIn("0xffffd020u", draw)
        self.assertNotIn("mp_king_nav", draw)

    def test_icons_by_exact_blue_name(self):
        nav = body("static void mp_goals_nav(hud_frame_t *f) {")
        for name in ('"default"', '"flag_blue"', '"ball_blue"', '"crown_blue"', '"target_blue"'):
            self.assertIn(name, nav)
        self.assertNotIn("_red", nav)   # OpenCE asks only the _blue names (one colour)
        self.assertIn("hud_game_nav_arrow(names[k])", nav)
        arrow = body("int hud_game_nav_arrow(const char *name) {", HUD)
        self.assertIn("strncmp(a->name, name, sizeof(a->name))", arrow)   # hud_nav_points.c:225-251: the exact name
        self.assertIn("hud_block_at(gb, &w->arrows", arrow)

    def test_who_sees_what_is_the_pure_helpers(self):
        nav = body("static void mp_goals_nav(hud_frame_t *f) {")
        for call in ("mp_king_nav(&r->mode_st.king, 0, at)", "mp_race_next_slot(&r->mode_st.race, 0)", "mp_ctf_nav_flag(&r->mode_st.ctf, g, 0, t, at)",
                     "mp_ctf_nav_capture(&r->mode_st.ctf, g, 0, at)", "mp_oddball_nav(o, 0, b, "):
            self.assertIn(call, nav)
        self.assertIn("r->match.game.v.goal_radar != MP_RADAR_NAV_POINT", nav)   # game_engine.c:5959-5985
        self.assertIn("gameplay.player.dead", nav)   # hud.c:1507: dead, no nav points
        self.assertIn("0.63f", nav)   # game_engine_set_goal_position z + 0.63
        self.assertIn("MPN_ADD(MPN_CROWN, 0.0f)", nav)   # mp_king_nav stands it 0.63 up already

    def test_los_is_every_frame_like_opence_and_nav_is_capped(self):
        nav = body("static void mp_goals_nav(hud_frame_t *f) {")
        self.assertNotIn("MP_NAV_LOS_TICKS", LEVEL)   # no cache: no departure (hud_nav_points.c:639-672, the campaign's loop)
        self.assertIn("np->occluded = coll_trace(cam, where[i], 0.0f, &los) && los.fraction < 0.995f;", nav)
        self.assertIn("n < HUD_MAX_NAV", nav)   # MAXIMUM_NUMBER_OF_NAV_POINTS 4
        self.assertIn('printf("MP goals: nav arrows', nav)   # the match's row, once (ready guard)
        self.assertIn("if (!ready) {", nav)

    def test_hooked_in_mp_only(self):
        call = LEVEL.index("mp_goals_nav(&f);")
        self.assertIn("#if DCE_MULTIPLAYER", LEVEL[call - 200:call])
        self.assertIn("if (mp_mode && !campaign_mode && f.visible) mp_goals_nav(&f);", LEVEL)
        decl = LEVEL.index("static void mp_goals_nav(hud_frame_t *f);")
        self.assertIn("#if DCE_MULTIPLAYER", LEVEL[decl - 40:decl])
        mp_block = HUD.index("#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER")
        self.assertGreater(HUD.index("int hud_game_nav_arrow("), mp_block)   # inside the MP block: the campaign's hud_game.o is unchanged

    def test_the_hud_tag_names_exist(self):   # the baked hudg: default / flag / target / ball / crown, blue
        import re
        pak = ROOT / "assets_build" / "hangemhigh" / "tags.pak"
        if not pak.exists():
            self.skipTest("no baked hangemhigh tags.pak")
        data = pak.read_bytes()
        for name in (b"default", b"flag_blue", b"target_blue", b"ball_blue", b"crown_blue"):
            self.assertTrue(re.search(re.escape(name) + rb"\x00", data), name)


if __name__ == "__main__":
    unittest.main()
