"""#473 F-SKULLBASHER P3: HEAD START (a Headhunter reward on the SKULLS page), the Boom skull in hand at every campaign start, the skull kept in every seat, "Two Heads are Better than One" on a second
pickup, and the DEBUG ALL SKULLS row. level.c is one unit that no host test links, so the wiring is pinned as source (like tests/test_skull_places.py); the page rows run in tests/profile_pages_test.c
(locked until Headhunter, session only, never packed) and the achievement bit in tests/profile_save_test.c."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


LEVEL = read("src/level.c")
MENU = read("src/menu.c")
MENU_H = read("src/menu.h")
DRAW = read("src/menu_draw.c")


def function(text, signature):
    start = text.index(signature)
    return text[start:text.index("\n}\n", start) + 3]


class HeadStart(unittest.TestCase):
    def test_the_flag_is_session_only(self):
        save = read("src/profile_save.h")
        self.assertIn("uint8_t head_start;", save)
        pack = function(save, "static inline unsigned prf_pack(")
        self.assertNotIn("head_start", pack)   # never in the file: a boot starts OFF
        unpack = function(save, "static inline int prf_unpack(")
        self.assertNotIn("head_start", unpack)
        profile = read("src/profile.h")
        self.assertIn("static inline int profile_head_start_unlocked(void) { return (profile.p.ach >> PRF_A_HEADHUNTER & 1u) != 0u; }", profile)
        self.assertIn("static inline int profile_head_start_on(void) { return profile.head_start && profile_head_start_unlocked(); }", profile)

    def test_the_words_are_gouaches(self):
        self.assertEqual(1, DRAW.count('"HEAD START"'))
        self.assertEqual(1, DRAW.count('"Begin each campaign level holding the Boom skull."'))
        self.assertLessEqual(len("Begin each campaign level holding the Boom skull."), 60)   # the menu note rule: one short sentence
        page = DRAW[DRAW.index("static void page_skulls("):DRAW.index("/* The SAVING corner")]
        self.assertEqual([], [s for s in re.findall(r'"([^"\n]*)"', page) if "ocked" in s])   # no "locked" word on screen (Gouache FINAL)

    def test_the_hold_starts_each_campaign_level(self):
        self.assertIn("static inline int skull_head_start(void) { return skull_world_ok() && (profile_head_start_on() || skull_all_on()); }", LEVEL)
        clear = "skull_held=0;skull_two=0;skull_carry_map=-1;skull_rush_end=skull_rush_last=0;"
        self.assertEqual(1, LEVEL.count(clear))
        after = LEVEL[LEVEL.index(clear):]
        line = after.split("\n")[1]
        self.assertIn("if(skull_head_start()) { skull_held=(uint8_t)(SKULL_BOOM+1u);skull_carry_map=(int8_t)map_current();", line)   # the same hold a pickup gives, after the clear
        self.assertIn("SKULL_BOOM = 4", LEVEL)
        self.assertNotIn("skull_taken(SKULL_BOOM", line)   # no find, no toast, no rush: Boom is the NAME and the drop id only

    def test_the_hold_is_not_the_boom_effect(self):
        on = re.search(r"static inline int skull_on\(unsigned skull\) \{ ([^\n]*) \}", LEVEL).group(1)
        self.assertNotIn("skull_held", on)   # skull_on reads the SKULLS page selection (and ALL SKULLS), never the hold

    def test_the_art_loads_on_every_map_it_starts_on(self):
        wanted = function(LEVEL, "static int skull_art_wanted(void) {")
        self.assertIn("skull_head_start()", wanted)

    def test_a_skull_no_model_draws_is_never_held(self):   # #474 (her b23 boot, b40 / c20: no ball model in the pak, the gun was blocked behind an invisible skull)
        for gate in ("#define SKULL_NO_FIRE() (skull_held && skull_world_ok() && skull_art_model >= 0 && player_vehicle < 0)",
                     "#define SKULL_IN_HAND() (skull_held && skull_world_ok() && skull_art_model >= 0)",
                     "#define BALL_IN_HAND() ((skull_held && skull_world_ok() && skull_art_model >= 0) || MP_BALL_HELD())"):
            self.assertIn(gate, LEVEL)
        drop = function(LEVEL, "static void skull_unseen_drop(void) {")
        self.assertIn("skull_held = 0; skull_two = 0; skull_carry_map = -1;", drop)
        self.assertEqual(1, drop.count("printf("))   # once: the flag is 0 afterwards
        sync = function(LEVEL, "static void skull_art_sync(void) {")
        self.assertIn("if (skull_art_tag == UINT32_MAX) { skull_unseen_drop(); return; }", sync)   # no row on the map
        self.assertIn("if (skull_art_model < 0) { skull_unseen_drop(); return; }", sync)           # the parked row did not load

    def test_every_seat_keeps_it(self):
        enter = function(LEVEL, "static void vehicle_player_enter(int vi, int seat) {")
        self.assertIn("if (skull_held && !skull_head_start()) {", enter)   # without HEAD START a seat still puts it down (#33)
        self.assertEqual(1, enter.count("skull_drop(stood);"))

    def test_two_heads(self):
        second = function(LEVEL, "static void skull_second_try(void) {")
        self.assertIn("skull_two=1;", second)
        self.assertIn("prf_unlock(&profile,profile_may_earn(),PRF_A_TWOHEADS)", second)   # the one gate every row has: a skull ON or a DEBUG cheat refuses it
        offer = function(LEVEL, "static int skull_take_offer(const float feet[3]) {")
        held = offer[offer.index("if(skull_held) {"):offer.index("const int slot=gameplay_nearest_skull")]
        self.assertIn("gameplay_nearest_skull(&gameplay,feet,SKULL_TAKE_REACH,&combat_world)", held)   # the same reach and sight test as a pickup
        self.assertIn("if(second>=0 && !skull_two) {", held)
        self.assertIn("swap_latched=1; skull_second_try();", held)
        self.assertLess(held.index("skull_second_try"), held.index("hud_game_skull_prompt(profile_skull_name(skull_held-1u),1)"))   # the press is the second pickup before it can start a drop
        self.assertIn("if(!skull_world_ok() || gameplay.player.dead || cinematic_on || player_vehicle>=0) return 0;", offer)   # never in a seat, a cutscene or a match; no campaign_armed gate since #474 (a6737ee4): an unarmed Chief takes a skull too

    def test_the_skull_grenade_mode_ends_with_the_skull(self):
        self.assertIn("skull_held=0;skull_two=0;skull_drop_seen=1;viewmodel_init();", LEVEL)   # a drop
        self.assertIn("{ skull_held=0;skull_two=0; }", LEVEL)   # another map
        self.assertIn("skull_held=checkpoint.skull_held;skull_two=0;", LEVEL)   # a revert

    def test_the_debug_row(self):
        self.assertEqual(2, MENU.count("{ VROW_SKULL_GRUNT, VROW_SKULL_ALL },"))   # the campaign table and the match table, one SKULLS tab
        self.assertIn("case VROW_SKULL_GRUNT: case VROW_SKULL_ALL: return 1;", MENU)   # greyed in a match
        self.assertIn("case VROW_SKULL_ALL: if (!menu_dev_image) return MENU_SILENT; m->video.skull_all ^= 1; break;", MENU)
        self.assertIn("m->video.skull_all = menu_dev_image && m->video.skull_all != 0;", MENU)
        self.assertIn("int skull_all;", MENU_H)
        self.assertIn("VROW_SKULL_ALL", MENU_H)
        self.assertIn("m->video.skull_all = 0;", read("src/settings.c"))   # never in HALOCFG
        self.assertNotIn("skull_all", read("src/settings.c").replace("m->video.skull_all = 0;", ""))
        self.assertIn("skull_all_opt = video && video->skull_all;", function(LEVEL, "static void video_apply_options("))
        gate = re.search(r"static inline int skull_all_on\(void\) \{ ([^\n]*) \}", LEVEL).group(1)
        self.assertEqual("return skull_all_opt && menu_dev_image && skull_world_ok();", gate)   # dev image, campaign only
        on = re.search(r"static inline int skull_on\(unsigned skull\) \{ ([^\n]*) \}", LEVEL).group(1)
        self.assertIn("skull_all_on() ? PRF_SKULL_MASK : 0u", on)   # every SHIPPED skull (the mask is applied to the sum)
        self.assertIn("& PRF_SKULL_SHIPPED", on)
        self.assertNotIn("skulls_selected |=", LEVEL)   # it touches no profile mask: profile_may_earn stays 1, achievements and finds stay ON
        self.assertIn("ALL SKULLS", DRAW[DRAW.index("/* LANG DEV BEGIN: debug_row_text"):])   # the row's words sit in the English-only dev region
        self.assertNotIn("ALL SKULLS", read("src/lang_en.json"))
        note = "Every skull on. Boom in hand at each start. Achievements on."   # Gouache FINAL 2026-11-23
        self.assertEqual(1, DRAW.count('"' + note + '"'))
        self.assertLessEqual(len(note), 60)


class NoBrokenStrings(unittest.TestCase):
    def test_no_printf_string_runs_over_a_line(self):
        """P3 shipped two printf literals with a raw line break in them (a \\n typed through a shell became a real newline): level.c did not compile in any cell, and the source pins above
        never saw it. A printf( line whose quotes do not pair, outside its trailing comment, is a broken literal."""
        for rel in ("src/level.c", "src/gameplay.c", "src/menu.c", "src/menu_draw.c"):
            for number, line in enumerate(read(rel).split("\n"), 1):
                at = line.find("printf(")
                if at < 0:
                    continue
                code = re.sub(r"'(?:\\.|[^'\\])'", "", line[at:])
                code = code.split("/*")[0].split("//")[0]
                code = re.sub(r"\\.", "", code)
                self.assertEqual(0, code.count('"') % 2, f"{rel}:{number}: a printf string literal runs over the end of the line")


if __name__ == "__main__":
    unittest.main()
