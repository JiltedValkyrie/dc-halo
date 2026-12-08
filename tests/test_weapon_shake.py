"""WEAPON SHAKE (#173, F-WEAPON-SHAKE): src/weapon_shake.h (the OpenCE firing damage camera shake table and rules, host tested by tests/weapon_shake_test.c),
the SETTINGS > CONTROLS row (src/menu.h, menu.c, menu_draw.c notes), HALOCFG byte 344 (src/settings.c, inverted: 1 = OFF), docs and the tracker row."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(path):
    return (ROOT / path).read_text(encoding="utf-8").replace("\r\n", "\n")


class Host(unittest.TestCase):
    def test_c(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("needs a compiler")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "w.exe"
            subprocess.run([cc, "-std=c11", "-fasm", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/weapon_shake_test.c"), "-o", str(exe), "-lm"], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(out.returncode, 0, out.stdout)
        self.assertIn("weapon_shake_test: ok", out.stdout)


class Pins(unittest.TestCase):
    def test_menu_row_and_notes(self):
        h, c, d = read("src/menu.h"), read("src/menu.c"), read("src/menu_draw.c")
        self.assertIn("CROW_RUMBLE, CROW_HEARTBEAT, CROW_REMAP", h)   # #197: WEAPON SHAKE no longer on CONTROLS (HEARTBEAT sits after RUMBLE STRENGTH, F-RUMBLE-HEARTBEAT)
        self.assertIn("VROW_TEXTURE_FILTER, /* SHADERS: */ VROW_WEAPON_SHAKE", h)
        self.assertIn("{ VROW_PARTICLES, VROW_VEHICLE_PARTICLES, VROW_WEAPON_SHAKE, VROW_FILTER },", c)   # #197 (Gouache): VIDEO > EFFECTS; FILTER after it since 2026-11-13
        self.assertIn("int weapon_shake;", h)
        self.assertIn('"RUMBLE STRENGTH", "HEARTBEAT", "REMAP CONTROLS"', d)
        self.assertIn('*label = "WEAPON SHAKE";', d)
        self.assertIn('"Your view kicks with each shot."', d)
        self.assertIn('"A steady view when you fire."', d)
        self.assertIn("m->weapon_shake = 1;   /* #173 */", c)   # default ON
        self.assertIn("m->weapon_shake = 1;   /* #197: WEAPON SHAKE sits on EFFECTS now; no preset sets it */", c)   # VIDEO's RESTORE DEFAULTS
        self.assertIn("before.g != m->weapon_shake", c)
        self.assertIn("case VROW_WEAPON_SHAKE: m->weapon_shake ^= 1;", c)

    def test_note_length_and_wording(self):
        for s in ("Your view kicks with each shot.", "A steady view when you fire."):
            self.assertLessEqual(len(s), 60)
            self.assertNotRegex(s, r"\b(shot|byte|table|tag|model|map)\b.*\b(byte|table|tag)\b")

    def test_save_byte(self):
        st, sh = read("src/settings.c"), read("src/settings.h")
        self.assertIn("#define SETTINGS_SIZE 371", sh)   # #276: bytes 345..360 the FLASHLIGHT bindings; 361-362 BRIGHTNESS / CONTRAST
        self.assertIn("#define SETTINGS_SIZE_OPTIONAL_SHAKE 344", sh)
        self.assertIn("out[SETTINGS_SIZE_OPTIONAL_SHAKE] = (uint8_t)((m->weapon_shake ? 0 : 1) | (m->filter_asked ? 2 : 0) | (m->video.hud_size & 3) << 4 | (m->heartbeat ? 0 : 0x80));", st)   # F-RUMBLE-HEARTBEAT: bit 7 = OFF   # #276: bit 6 RETIRED (AUTO FLASHLIGHT removed)   # #234 HUD SIZE: bits 4-5 (bits 0-3 shake / filter_asked / eye adapt kept)   # #218: bits 2-3 beside them   # #212: bit 1 beside it
        self.assertIn("m->weapon_shake = size > SETTINGS_SIZE_OPTIONAL_SHAKE ? !(data[SETTINGS_SIZE_OPTIONAL_SHAKE] & 1) : 1;", st)
        self.assertIn("m->video.hud_size = size > SETTINGS_SIZE_OPTIONAL_SHAKE && (data[SETTINGS_SIZE_OPTIONAL_SHAKE] >> 4 & 3) <= HUD_SIZE_MAX ? data[SETTINGS_SIZE_OPTIONAL_SHAKE] >> 4 & 3 : 0;", st)   # #234: bits 4-5 read back, an older save 0 (100 %)
        self.assertIn("#define VERSION 45", st)   # no version step

    def test_fire_hook_first_person(self):
        lv = read("src/level.c")
        self.assertIn("if (!seated_fire) weapon_shake_fire(weapon.kind", lv)
        self.assertIn("ws_option_on = pause_menu ? pause_menu->weapon_shake : 1;", lv)
        self.assertIn("ws_shake.valid = 0;   /* #173", lv)
        # #192: every way the tick goes back or a level starts ends the shake (OpenCE player_effects.c:343 new map, :626-645 death)
        self.assertIn("if (ticks_run < 0) { s->valid = 0; return 0; }", read("src/weapon_shake.h"))
        begin = lv[lv.index("static int campaign_begin_state(unsigned difficulty) {"):]
        self.assertIn("ws_shake.valid = 0; memset(shake_translation, 0, sizeof(shake_translation)); memset(shake_rotation, 0, sizeof(shake_rotation));", begin[:begin.index("gameplay_init(&gameplay")])
        died = lv[lv.index("static void player_died(const float pos[3]) {"):]
        self.assertIn("ws_shake.valid = 0;   /* #192", died[:died.index("\n}\n")])
        restore = lv[lv.index("static int restore_checkpoint(void) {"):]
        self.assertLess(restore.index("ws_shake.valid = 0;   /* #192"), restore.index("gameplay_copy(&gameplay,&checkpoint.combat)"))

    def test_docs_and_tracker(self):
        doc, gaps = read("docs/CONTROLS.md"), read("docs/plans/FEATURE_GAPS.md")
        self.assertIn("WEAPON SHAKE (#173", doc)
        self.assertIn("byte 344", doc)
        self.assertRegex(gaps, r"\| F-WEAPON-SHAKE \(#173\) \|")
        self.assertIn("tests/weapon_shake_test.c", gaps)

    def test_no_local_paths(self):
        for p in ("src/weapon_shake.h", "tests/weapon_shake_test.c"):   # this file holds the pattern itself
            self.assertNotRegex(read(p), r"[A-Za-z]:\\|/Users/|/home/")


class Label(unittest.TestCase):
    def test_on_shows_on(self):   # Parity v3 send-back: on_off = {"OFF", "ON"}, so the index is !!weapon_shake, as INVERT
        d = read("src/menu_draw.c")
        self.assertIn('static const char *const on_off[2] = { "OFF", "ON" };', d)
        self.assertIn("chips_from(&row_chips, on_off, 2, !!m->weapon_shake);", d)   # #197: the EFFECTS row's chips
        self.assertIn('snprintf(value, cap, "%s", m->weapon_shake ? "ON" : "OFF");', d)
        self.assertNotIn("weapon_shake ? 0 : 1", d)


if __name__ == "__main__":
    unittest.main()
