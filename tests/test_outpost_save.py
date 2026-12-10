"""OUTPOST O1 (docs/archive/outpost/OUTPOST.md): the HALOPOST save and the roster table, host tests, and the source pins that keep the departure label and the wiring."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


class OutpostSave(unittest.TestCase):
    def test_host(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("needs a compiler")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "t.exe"
            subprocess.run([cc, "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/outpost_save_test.c"), str(ROOT / "src/outpost_vmu.c"), "-lm", "-o", str(exe)], check=True)
            result = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("outpost_save_test: ok", result.stdout)

    def test_labels_and_wiring(self):
        for path in ("src/outpost_save.h", "src/outpost_vmu.c"):
            self.assertIn("DEPARTURE", read(path), path)
        save = read("src/outpost_save.h")
        for needle in ('#define OPS_FILE_NAME "HALOPOST"', "#define OPS_FILE_BYTES 896", "#define OPS_ROSTER 21"):
            self.assertIn(needle, save, needle)
        main = read("src/main.c")
        self.assertIn("outpost_load()", main)

    def test_hub(self):
        """O1: the main row opens the hub under OUTPOST_RELEASE, MISSIONS is the FIREFIGHT page, QUARANTINE needs the switch."""
        menu, draw, header = read("src/menu.c"), read("src/menu_draw.c"), read("src/menu.h")
        self.assertIn("PAGE_OUTPOST", header)
        self.assertIn("#define MENU_FF_SIDES 3", header)
        self.assertIn("menu_ff_side_ok", header)
        self.assertIn("m->page = !OUTPOST_RELEASE ? PAGE_FIREFIGHT : (m->op.flags & OPS_F_PROFILE) ? (m->train_new ? PAGE_OP_FIELDOPS : PAGE_OUTPOST) : PAGE_OP_PROFILE;", menu)
        self.assertIn("PAGE_OP_PROFILE", header)
        self.assertIn("static void page_op_profile(", draw)
        self.assertIn("static void page_op_interests(", draw)
        self.assertIn("outpost = menu.op;", read("src/main.c"))
        if (ROOT / "docs/archive/ui/MENU_LAYOUT.md").exists():
            self.assertIn("PROFILE (O4", read("docs/archive/ui/MENU_LAYOUT.md"))
        self.assertIn("static void page_outpost(", draw)
        self.assertIn('"QUARANTINE"', draw)
        self.assertIn("a Halo: DCE DEPARTURE", draw)
        if (ROOT / "docs/archive/ui/MENU_LAYOUT.md").exists():
            self.assertIn("OUTPOST hub (O1", read("docs/archive/ui/MENU_LAYOUT.md"))

    def test_run_team_host(self):
        """O2: what a run earns, the first clear's unlock, the team's seats into the match's slots (host)."""
        cc = shutil.which(os.environ.get("CC", "gcc"))
        inc = next((c for c in (ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include", Path(os.environ.get("SH4ZAM", "")) / "include") if (c / "sh4zam/shz_sh4zam.h").exists()), None)
        if not cc or inc is None:
            self.skipTest("needs a compiler and third_party/SH4DER-PVR/third_party/sh4zam")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "t.exe"
            subprocess.run([cc, "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(inc), str(ROOT / "tests/outpost_run_test.c"), str(ROOT / "src/outpost_vmu.c"), "-lm", "-o", str(exe)], check=True)
            result = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("outpost_run_test: ok", result.stdout)

    def test_roster_arena_armour_wiring(self):
        """O2 / O6 / O12: the ROSTER page, the 16 arena picks and the ARMOUR UP page are wired, the run pays before HALOPOST is written, the team reaches the slots."""
        level, main, draw, menu, header = read("src/level.c"), read("src/main.c"), read("src/menu_draw.c"), read("src/menu.c"), read("src/menu.h")
        self.assertIn("#define MENU_FF_ARENAS 16", header)
        self.assertIn("PAGE_OP_ROSTER", header)
        self.assertIn("PAGE_OP_ARMOUR_UP", header)
        self.assertIn("static void page_op_roster(", draw)
        self.assertIn("static void page_op_armour_up(", draw)
        self.assertIn("ops_bot_recruit(&m->op, id)", menu)
        record = level[level.index("static void firefight_record_run(void) {"):][:2200]
        self.assertLess(record.index("firefight_outpost_award(e.score, e.won);"), record.index("firefight_mission_record();"))   # SUPPLY first, then the file
        self.assertIn("ffa_team_cap_get() >= 0 && ff_match_bots > ffa_team_cap_get()", level)
        self.assertIn("ffa_slot_callsign[k]", level)
        self.assertIn("ot_apply(&outpost)", main)
        self.assertIn("ot_clear();", main)
        self.assertIn("static void ff_arenas_refresh(menu_t *m)", main)
        self.assertIn("oa_armour_up(tier_before,menu.op.tier,level_outpost_mark_vi_available())", main)   # the story chain raises the tier (C05 MARK V, C15 MARK VI)
        self.assertNotIn("oa_armour_up(earned_before", main)
        allies = read("src/firefight_allies.h")
        self.assertIn("ffa_slot_callsign[slot - 1]", allies)
        if (ROOT / "docs/archive/ui/MENU_LAYOUT.md").exists():
            self.assertIn("ROSTER (O2", read("docs/archive/ui/MENU_LAYOUT.md"))
        self.assertIn("**ROSTER** lists 21 people", read("docs/GAME_GUIDE.md"))

    def test_run_setup_wiring(self):
        """Before every OUTPOST run main.c sets the player's body (03), the voices (53) and the base (69); the page's song follows the page (53); Mark VI comes from the disc, not a literal."""
        main, level, header = read("src/main.c"), read("src/level.c"), read("src/level.h")
        for needle in ("level_set_outpost_player(1, oa_shown_tier(oa_tier_for(o->chain, o->tier), vi)", "ob_player_swatch_nearest(opp_colour_argb(o->colour))", "ov_set_cast(cast);", "level_outpost_base(o->base, o->armoury_pick);",
                       "ot_apply(&outpost); outpost_run_setup(&outpost);", "audio_music_select(outpost_music_track(om))", "om_last = -1;", "level_outpost_mark_vi_available()"):
            self.assertIn(needle, main, needle)
        self.assertNotIn("oa_armour_up(tier_before,menu.op.tier,1)", main)
        self.assertIn("int level_outpost_mark_vi_available(void)", header)
        self.assertIn("int level_outpost_mark_vi_available(void) {", level)
        self.assertIn("obase_run_supply(score, won, medals, first_clear, waves_cleared)", read("src/outpost_run.h"))
        self.assertIn("b[13] = o.armoury_pick;", read("src/outpost_save.h"))

    def test_base_page(self):
        """O9: the BASE page buys with obase_buy, picks the ARMOURY weapon into HALOPOST, launches the range through main.c (launch 10); the hub row and the page song exist."""
        menu, draw, header, main = read("src/menu.c"), read("src/menu_draw.c"), read("src/menu.h"), read("src/main.c")
        self.assertIn("OP_ROW_BASE", header)
        self.assertIn("PAGE_OP_BASE", header)
        self.assertIn("static void page_op_base(", draw)
        self.assertIn("obase_buy(m->op.base, &m->op.supply, (unsigned)m->base_row, engineer)", menu)
        self.assertIn("m->launch_level = 10;", menu)
        self.assertIn("else if(action==10)", main)
        self.assertIn("level_outpost_range(&menu.controls,&menu.video", main)
        self.assertIn("case PAGE_OP_BASE: return OM_BASE;", main)
        if (ROOT / "docs/archive/ui/MENU_LAYOUT.md").exists():
            self.assertIn("BASE (O9", read("docs/archive/ui/MENU_LAYOUT.md"))
        self.assertIn("**BASE** (the hub", read("docs/GAME_GUIDE.md"))

    def test_chat_follows_the_seats(self):
        """O8: the chat names, colours, lines, talk weights and typed names follow the seated roster bots; the lines image is opened for a run with a team and freed after it."""
        chat, level, slots = read("src/firefight_chat.h"), read("src/level.c"), read("src/firefight_slots.h")
        for needle in ("static inline int ffc_persona(int bot)", "ffc_line_hook(bot, situation)", "static inline unsigned ffc_talk(int bot)", "ffc_names_make(int bot, ffc_names_t *n) {\n    const int pe = ffc_persona(bot);"):
            self.assertIn(needle, chat, needle)
        self.assertNotIn("ffb_people[c->wheel_target - 1]", chat)
        for needle in ("static void firefight_lines_open(void)", "firefight_lines_open();   /* OUTPOST", "ffc_line_hook = firefight_chat_line;", "firefight_lines_close();", 'outpost_file_load("outpost_lines.bin", &n)'):
            self.assertIn(needle, level, needle)
        for needle in ("ffa_slot_callsign[3] __attribute__((weak))", "ffc_line_hook)(int slot, int situation) __attribute__((weak))"):
            self.assertIn(needle, slots, needle)
        self.assertIn('#include "firefight_slots.h"', read("src/firefight_allies.h"))


if __name__ == "__main__":
    unittest.main()
