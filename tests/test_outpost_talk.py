"""OUTPOST TALK page engine (Halo: DCE DEPARTURE; docs/archive/outpost/OUTPOST.md 3.5): src/outpost_talk.c with the real lines image (tools/assets/outpost_lines.py), on the host, and the wiring pins."""
import importlib.util
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


def sh4zam_include():
    for candidate in (ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include", Path(os.environ.get("SH4ZAM", "")) / "include"):
        if (candidate / "sh4zam/shz_sh4zam.h").exists():
            return candidate
    return None


class OutpostTalk(unittest.TestCase):
    def test_engine_host(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        inc = sh4zam_include()
        if not cc or inc is None:
            self.skipTest("needs a compiler and SH4ZAM")
        spec = importlib.util.spec_from_file_location("outpost_lines", ROOT / "tools/assets/outpost_lines.py")
        lines = importlib.util.module_from_spec(spec)
        sys.modules["outpost_lines"] = lines
        spec.loader.exec_module(lines)
        with tempfile.TemporaryDirectory() as directory:
            image = Path(directory) / "lines.bin"
            image.write_bytes(lines.pack(lines.load(ROOT / "tools/assets/outpost_lines")))
            exe = Path(directory) / "t.exe"
            subprocess.run([cc, "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(inc), str(ROOT / "tests/outpost_talk_test.c"),
                            *[str(ROOT / "src" / s) for s in ("outpost_talk.c", "menu.c", "lang.c", "controls.c", "map.c")], "-lm", "-o", str(exe)], check=True)
            result = subprocess.run([str(exe), str(image)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("outpost_talk_test: ok", result.stdout)

    def test_wiring(self):
        header, menu, draw, main = read("src/menu.h"), read("src/menu.c"), read("src/menu_draw.c"), read("src/main.c")
        self.assertIn("PAGE_OP_CODEX, PAGE_OP_TALK", header)
        self.assertIn("m->page = PAGE_OP_CODEX; m->cdx_tab = 0; m->cdx_row = 0; m->cdx_scroll = 0;", menu)
        self.assertIn("outpost_talk_open(m, m->cdx_row);", menu)
        self.assertIn("outpost_talk_pick(m)", menu)
        self.assertIn("if (outpost_talk_close) outpost_talk_close();", menu)
        self.assertIn("static void page_op_codex(", draw)
        self.assertIn("static void page_op_talk(", draw)
        self.assertIn("case PAGE_OP_TALK: return OM_TALK;", main)
        self.assertIn("outpost_talk_new_run", main)
        talk = read("src/outpost_talk.h")
        self.assertEqual(talk.count("__attribute__((weak))"), 4)   # the menu host tests link menu.c without outpost_talk.c
        if (ROOT / "docs/archive/ui/MENU_LAYOUT.md").exists():
            self.assertIn("TALK (O8", read("docs/archive/ui/MENU_LAYOUT.md"))
        self.assertIn("PAGE_OP_TALK, PAGE_OP_REWARD", header)
        self.assertIn("PAGE_OP_STORY", header)   # playable story entry, separate from CODEX archive
        self.assertIn("m->launch_level = 11;", menu)
        self.assertIn("m->launch_level = 12;", menu)
        self.assertIn("else if(action==11)", main)
        self.assertIn("else if(action==12)", main)
        self.assertIn("level_outpost_reader_doc(&menu.video,&story_doc.doc", main)
        self.assertIn("menu.op.flags|=OPS_F_INTRO_SEEN;", main)
        self.assertIn("menu.page=PAGE_OP_REWARD;", main)
        self.assertIn("static void page_op_codex_story(", draw)
        self.assertIn("if (m->cdx_tab) { page_op_codex_story(p, m); return; }", draw)
        self.assertIn("static void page_op_reward(", draw)
        self.assertIn("**ARCHIVE** (the CODEX", read("docs/GAME_GUIDE.md"))
        self.assertIn("**CODEX**", read("docs/GAME_GUIDE.md"))

    def test_trust_wiring(self):
        """O7: the run counts trust (waves together, revives), the byte moves once at the end through COMMS, the tier feeds the perks at the start."""
        level = read("src/level.c")
        for needle in ("static void firefight_oaf_begin(void)", "oaf_run_begin(&ff_oaf, outpost.interests, interests);", "ff_bot_affinity[i] = id >= 0 ? (uint8_t)oaf_tier(outpost.bot[id].affinity) : imp >= 0 ? (uint8_t)oaf_tier(outpost.import[imp].affinity) : 0u;",
                       "oaf_wave_won(&ff_oaf, together);", "oaf_revived(&ff_oaf, id);", "orun_trust(before, oaf_commit(&ff_oaf, id, before, 0), obase_comms_gain_pm(ff_base))",
                       "firefight_oaf_begin();   /* O7"):
            self.assertIn(needle, level, needle)
        award = level[level.index("static void firefight_outpost_award("):][:1600]
        self.assertLess(award.index("firefight_oaf_commit();"), award.index("orun_award_unlock("))
        self.assertIn("static inline unsigned orun_trust(", read("src/outpost_run.h"))

    def test_seated_bot_drives_by_its_own_trait(self):
        """A roster bot in a seat decides about the Warthog by its own driving trait, not by the companion of that seat (level.c ffh_bot_t)."""
        self.assertIn("o->drive_pref = ot_slot_roster((int)i) >= 0 ? opr_rows[ot_slot_roster((int)i)].drive_pref : ot_slot_import((int)i) >= 0 ?", read("src/level.c"))   # ot_slot_roster: an import id (the Friend ID) is never a roster row
        self.assertIn("_Static_assert((int)OPR_DRIVE_LOVES == (int)FFB_PREF_LOVES", read("src/outpost_team.h"))


if __name__ == "__main__":
    unittest.main()
