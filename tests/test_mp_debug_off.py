"""F-MP-DEBUG-OFF (her order 2026-11-05): every debug enhancement and cheat is OFF in a MULTIPLAYER match, a match shows debug INFORMATION only. Source pins, in the style of
test_god_mode.py: the INFO / CHEAT split (menu.h), the mask in level.c video_apply_options (mp_mode is the constant 0 in the campaign ELF, so the campaign and FIREFIGHT
behave as before), the guards on GODMODE, GIVE and TELEPORT, the greyed rows of the MP ELF (menu.c menu_dbg_row_locked, menu_draw.c). The row behaviour itself runs in
tests/mp_menu_test.c (built by test_mp_engine.py with -DDCE_MULTIPLAYER=1) and tests/menu_test.c (the campaign ELF locks nothing)."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8")


def function(text, signature):
    at = text.index(signature)
    return text[at:text.index("\n}\n", at) + 3]


class MpDebugOff(unittest.TestCase):
    def test_info_and_cheat_split(self):
        menu_h = read("src/menu.h")
        self.assertIn("#define MENU_DBG_INFO (MENU_DBG_MEMLOG | MENU_DBG_LOGSCREEN | MENU_DBG_KEEPNAMES)", menu_h)
        self.assertIn("#define MENU_DBG_CHEAT (MENU_DBG_ALL & ~MENU_DBG_INFO)", menu_h)
        bits = dict(re.findall(r"(MENU_DBG_[A-Z_]+) = (\d+)u", menu_h))
        info = {"MENU_DBG_MEMLOG", "MENU_DBG_LOGSCREEN", "MENU_DBG_KEEPNAMES"}
        self.assertEqual(sum(int(v) for k, v in bits.items() if k in info), 7)   # bits 0-2: what settings.c saves in byte 322 bits 5-7
        self.assertEqual(len([k for k in bits if k not in info and k != "MENU_DBG_ALL"]), 22)   # every other bit is a cheat (#122 GRENADE_FLEE the 14th, #441 DETOUR_MEMO the 15th and AI_UNREACHABLE the 16th and AI_SWARM the 17th and AI_DETOUR_BUDGET the 18th and AI_SKIP_ASYNC the 19th, BSP_CHUNKS the 20th (031aafa9), AI_FAST_COLL the 21st (1a128a4b) and AI_HENS_EYES the 22nd (a0f7fda6), all above MENU_DBG_ALL)

    def test_level_masks_the_cheat_bits_in_a_match(self):
        level = read("src/level.c")
        apply_ = function(level, "static void video_apply_options(const video_t *video) {")
        order = [apply_.index(s) for s in (
            "dbg_bits = menu_dev_image && video ? video->debug_bits : 0u;",
            "if (firefight_mode) dbg_bits &= ~MENU_DBG_GOD;",
            "if (mp_mode) dbg_bits &= MENU_DBG_INFO;",
            "dbg_ladder = menu_dev_image && video && !mp_mode ? video->debug_ladder : 0;",
            "env_caps_apply();   /* again: COMPARE > SPHERE CAP OFF reads dbg_bits */")]
        self.assertEqual(order, sorted(order))   # masked before anything reads dbg_bits
        self.assertIn("dbg_ship_cards = menu_dev_image && video && video->debug_ship_cards && !mp_mode;", apply_)
        self.assertIn("dbg_all_cards = menu_dev_image && video && video->debug_all_cards && !mp_mode;", apply_)
        # the campaign ELF: mp_mode is the constant 0 (level.c), the added tests fold away
        self.assertIn("#define mp_mode 0", level)
        # the serial flip and the upfail list are information: left as they were
        self.assertIn("dbg_upfails = menu_dev_image && video && video->debug_upfails;", apply_)
        self.assertIn("serial_flood = menu_dev_image && video && video->debug_serial;", apply_)   # PARITYTEST tier: the row is the flood
        self.assertIn("serial_verbose = SERIAL_VERBOSE || serial_flood;", apply_)

    def test_every_reader_of_a_cheat_is_inert_in_a_match(self):
        level = read("src/level.c")
        self.assertIn("static int god_active(void) { return campaign_mode && !firefight_mode && !mp_mode && (dbg_bits & MENU_DBG_GOD) != 0; }", level)
        self.assertIn("if (menu_debug_give && menu_dev_image && !mp_mode && !cinematic_on && !cinema_mode && !gameplay.player.dead)", level)
        self.assertIn("menu_debug_give = 0;", level[level.index("if (menu_debug_give && menu_dev_image && !mp_mode"):][:900])   # the request is dropped either way
        tele = function(level, "static void debug_teleport_frame(void) {")
        self.assertIn("menu_debug_clusters = menu_dev_image && !cinema_mode && !mp_mode ?", tele)
        self.assertIn("if (v >= 0 && vp && menu_dev_image && !mp_mode &&", tele)
        self.assertIn("if (!menu_dev_image || mp_mode || !debug_cluster_ok(c) ||", tele)
        # the other readers get their bit from dbg_bits only (masked): no second source
        for reader in ("gameplay_set_freeze_ai((dbg_bits & MENU_DBG_FREEZE)", "gameplay_set_perception(PERCEPTION_NOW())",
                       "bipmove_set_surface_reject(!(dbg_bits & MENU_DBG_REJECT_OFF))", "objcoll_set_mover_hulls((dbg_bits & MENU_DBG_BOULDER_HULLS) != 0)"):
            self.assertIn(reader, level)
        # F21: the flag also comes on by the compile time PERCEPTION_ON (1 in the campaign image, never in a match: !mp_mode here and PERCEPTION_ON 0 in the MP objects); the debug row still comes from dbg_bits only
        self.assertIn("#define PERCEPTION_NOW() perception_starts_on((dbg_bits & MENU_DBG_PERCEPTION) != 0, PERCEPTION_ON, mp_mode, gameplay.difficulty)", level)
        self.assertEqual(len(re.findall(r"video->debug_bits|\.debug_bits|->debug_bits", level)), 1)   # level.c reads the saved set once, at video_apply_options
        # the viewer's fly code needs !campaign_mode, and a match sets campaign_mode
        self.assertIn("if (pressed && !campaign_mode) {   /* viewer-only fly code", level)
        self.assertIn("    campaign_mode = 1;", level[level.index("static int level_multiplayer_run("):][:3000])   # level_multiplayer / _online share the body (PR #55)

    def test_gallery_profile_carries_no_debug_bits(self):
        self.assertIn("v.debug_bits = 0u;", read("src/gallery.h"))

    def test_mp_elf_rows_are_greyed_and_inert(self):
        menu_c, draw = read("src/menu.c"), read("src/menu_draw.c")
        lock = function(menu_c, "int menu_dbg_row_locked(int row) {")
        self.assertIn("#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER", lock)
        for row in ("DEBUG_SHIP_CARDS", "DEBUG_ALL_CARDS", "DEBUG_LADDER", "CMP_HIDE", "CMP_TREES", "CMP_ROCKS", "CMP_BALANCED", "CMP_SPHERE", "CMP_PERCEPTION", "CMP_BOULDER_HULLS",
                    "CMP_REJECT_OFF", "CMP_KEEP_ON", "DEBUG_GRENADE_FLEE", "TOOL_TELEPORT", "TOOL_NEXT", "TOOL_GOD", "TOOL_FREEZE", "TOOL_VIS", "TOOL_LIFT", "TOOL_GIVE_SHIELD", "TOOL_GIVE_CAMO", "TOOL_THEATRE", "DEBUG_AI_MOVE_HZ", "DEBUG_DETOUR_MEMO", "DEBUG_AI_UNREACHABLE", "DEBUG_AI_SWARM", "DEBUG_AI_DETOUR_BUDGET", "DEBUG_AI_SKIP_ASYNC"):
            self.assertIn("case VROW_" + row, lock)
        for row in ("DEBUG_INFO", "DEBUG_LOGSCREEN", "DEBUG_MEMLOG", "DEBUG_SERIAL", "DEBUG_UPFAILS", "DEBUG_KEEPNAMES"):
            self.assertNotIn("VROW_" + row, lock)   # the information rows stay live
        self.assertIn("    (void)row;\n    return 0;", lock)   # the campaign ELF: nothing locked
        self.assertIn("if (menu_dbg_row_locked(video_tab_rows[m->video_tab][*row])) return MENU_SILENT;", menu_c)
        self.assertIn("const int dbg_off = menu_dbg_row_locked(row_id);", draw)
        self.assertIn('if (dbg_off) { lang_snprintf(shown[r], sizeof(shown[r]), "OFF"); note = "Off in a match."; }', draw)
        self.assertIn("const int locked = dbg_off ||", draw)
        self.assertIn("int menu_dbg_row_locked(int row);", read("src/menu.h"))

    def test_the_note_is_what_not_where(self):
        note = "Off in a match."
        self.assertLessEqual(len(note), 60)

    def test_saved_set_untouched(self):
        # the masks are on the way into the game: settings.c still saves and loads the player's own set (campaign), the MP ELF's menu does not sanitize it away
        settings = read("src/settings.c")
        self.assertNotIn("MENU_DBG_INFO", settings)
        self.assertNotIn("mp_mode", settings)
        self.assertNotIn("menu_dbg_row_locked", read("src/settings.c"))


if __name__ == "__main__":
    unittest.main()
