"""The Friend ID in the field (M3a / M3b / the safe part of M3c; a Halo: DCE DEPARTURE): an imported bot takes a seat, flies, speaks and earns trust. Host tests plus the source pins that keep an import id out
of every roster indexed reader in level.c and main.c. Nothing here boots or links the SH-4 build."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


def function_body(text, signature):
    """The text of a C function from its signature to the closing brace at column 0."""
    start = text.index(signature)
    end = text.index("\n}\n", start)
    return text[start:end + 3]


class ImportTeamHost(unittest.TestCase):
    def test_host(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        inc = next((c for c in (ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include", Path(os.environ.get("SH4ZAM", "")) / "include") if (c / "sh4zam/shz_sh4zam.h").exists()), None)
        if not cc or inc is None:
            self.skipTest("needs a compiler and third_party/SH4DER-PVR/third_party/sh4zam")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "t.exe"
            subprocess.run([cc, "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(inc), str(ROOT / "tests/outpost_import_team_test.c"), "-lm", "-o", str(exe)], check=True)
            result = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("outpost_import_team_test: ok", result.stdout)


class ImportTeamSource(unittest.TestCase):
    def test_labels(self):
        for path in ("src/outpost_import_bot.h", "tests/outpost_import_team_test.c"):
            self.assertIn("DEPARTURE", read(path), path)
        self.assertIn("SH4ZAM does not apply", read("src/outpost_import_bot.h"))

    def test_no_roster_index_by_slot_id_without_an_import_check(self):
        """level.c, main.c and the headers never index opr_rows[] with ffa_slot_id: a roster read goes through ot_slot_roster, an import through ot_slot_import."""
        for path in ("src/level.c", "src/main.c", "src/outpost_team.h", "src/firefight_chat.h", "src/menu_draw.c"):
            text = read(path)
            self.assertIsNone(re.search(r"opr_rows\[\s*\(?\s*(?:int\s*\)\s*)?ffa_slot_id", text), path)
            self.assertIsNone(re.search(r"opr_rows\[[^\]]*ffa_slot_id", text), path)
        level, main = read("src/level.c"), read("src/main.c")
        self.assertIn("static int ff_oaf_id(int bot) { return OUTPOST_RELEASE ? ot_slot_roster(bot) : -1; }", level)
        self.assertIn("opr_rows[ot_slot_roster((int)i)].drive_pref", level)
        self.assertIn("ot_slot_import((int)i) >= 0 ? (uint8_t)oib_drive_pref(", level)
        self.assertIn("const opr_row_t *r = &opr_rows[ot_slot_roster((int)k)];", main)
        self.assertIn("if (ot_slot_roster((int)k) < 0) continue;", main)
        self.assertIn("ov_pick((unsigned)oib_female(&o->import[imp]), ob_crc32(tag, tl, 0))", main)   # the voice of an import follows its TAG, never a roster row

    def test_chat_line_never_routes_an_import_id_as_an_owner(self):
        level = read("src/level.c")
        body = function_body(level, "static const char *firefight_chat_line(int slot, int situation) {")
        self.assertIn("oct_event_line_import(", body)
        self.assertIn("oib_chat_voice(im)", body)
        self.assertIn("if (ot_slot_roster(slot) < 0) return NULL;", body)
        # the owner call is after the import branch and takes a roster id only
        self.assertLess(body.index("oct_event_line_import("), body.index("oct_event_line(&ff_lines"))
        self.assertLess(body.index("if (ot_slot_roster(slot) < 0) return NULL;"), body.index("oct_event_line(&ff_lines"))
        chat = read("src/outpost_chat.h")
        imp = function_body(chat, "static inline const char *oct_event_line_import(")
        self.assertIn("q.bot = -1;", imp)
        self.assertIn("q.flirt_ok = 0;", imp)
        self.assertIn("OAF_WALKIN_MAX", imp)

    def test_body_and_skill_wiring(self):
        level = read("src/level.c")
        row = function_body(level, "static const ffs_row_t *firefight_bot_row(unsigned i) {")
        self.assertIn("ffs_row_from_roster(oib_skill(im), oib_marine(im), FFS_NO_WEAPON, oib_drive_pref(im), FFS_NO_DRIVE_SKILL, 0)", row)
        kind = function_body(level, "static void ff_slot_kind(unsigned slot, const char *callsign, uint8_t *spartan, uint8_t *female) {")
        self.assertIn("ot_slot_import((int)slot - 1)", kind)
        prep = function_body(level, "static void ff_squad_prepare(void) {")
        self.assertIn("ff_slot[k] = oib_slot(&outpost.import[imp], names[k]);", prep)
        self.assertLess(prep.index("ob_squad_slots("), prep.index("oib_slot("))
        self.assertLess(prep.index("oib_slot("), prep.index("ob_rows_mask(ff_slot, bots)"))   # the copy row still goes through the VRAM guard
        self.assertIn("A MARK VI is drawn as MARK V", read("src/outpost_import_bot.h"))   # the departure is stated in the header

    def test_trust_wiring(self):
        level = read("src/level.c")
        self.assertIn("static oaf_run_t ff_oaf_imp;", level)
        self.assertIn("oib_run_begin(&ff_oaf_imp, &outpost);", level)
        self.assertIn("oib_trust_after(&ff_oaf_imp, (unsigned)imp, before, obase_comms_gain_pm(ff_base))", level)
        self.assertIn("oaf_wave_won(&ff_oaf_imp, together_imp);", level)
        self.assertIn("oaf_commit(r, (int)slot, before, 1)", read("src/outpost_import_bot.h"))   # walkin = 1: the TRUSTED cap

    def test_team_and_menu_wiring(self):
        team, menu, header, draw = read("src/outpost_team.h"), read("src/menu.c"), read("src/menu.h"), read("src/menu_draw.c")
        self.assertIn("static char ot_import_name_buf[OPS_IMPORTS][8];", team)
        self.assertIn("ops_import_name(im, ot_import_name_buf[k]);", team)
        self.assertIn("ffa_slot_talk[n] = 2;", team)
        self.assertIn("if (ops_id_recruited(&m->op, id)) { if (ids) ids[n] = (uint8_t)id; n++; }", header)
        self.assertIn("(unsigned)OPS_ID_IMPORT0 + (unsigned)imp", menu)
        self.assertIn("if (!ops_id_recruited(&m->op, id)) return MENU_SILENT;", menu)
        self.assertNotIn("comes in a later build", draw)
        self.assertNotIn("seating a friend comes in the next piece", menu)
        self.assertIn("ops_import_name(&m->op.import[ids[i] - OPS_ID_IMPORT0], friend_name)", draw)   # the PLAYERS note names an import from the save
        slots = read("src/firefight_slots.h")
        self.assertIn("#define FFA_ID_IMPORT0 21", slots)
        self.assertIn("FFA_ID_IMPORT0 == OPS_ID_IMPORT0", team)   # the two numberings are pinned together

    def test_chat_names_follow_the_pin(self):
        chat = read("src/firefight_chat.h")
        self.assertIn("ffc_names_make(int bot, ffc_names_t *n) {\n    const int pe = ffc_persona(bot);", chat)
        self.assertIn("ffc_resolve_shared_tag(names, count, hit, w, next)", chat)

    def test_chat_owner_space_stays_clear(self):
        """Import ids are 21..28, below the chat's voice banks (32..): no id of an import reaches oct_pick_index as an owner."""
        save, chat = read("src/outpost_save.h"), read("src/outpost_chat.h")
        self.assertIn("#define OPS_ID_IMPORT0 OPS_ROSTER", save)
        self.assertIn("#define OCT_VOICE_BASE 32", chat)
        self.assertIn("#define OPS_ID_WALKIN0 (OPS_ID_IMPORT0 + OPS_IMPORTS)", save)


if __name__ == "__main__":
    unittest.main()
