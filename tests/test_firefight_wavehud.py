"""The always-on WAVE plate, the last enemies' markers, HOLD B for the chat wheel and the keyboard prompt of OUTPOST FIREFIGHT (src/firefight_wavehud.h, firefight_chat.h ffc_bhold_update, level.c). Halo: DCE
DEPARTURE, not OpenCE. Her second playtest: no wave counter until a new wave began, the last enemy takes a while to find, holding up and the stick for the wheel is hard, a keyboard beside the pad did
nothing and she did not know how to type. The host test runs the lines, the plate and the markers; the chat test (tests/test_firefight_chat.py) runs the B hold; the pins cover the wiring and the texts.
Run: python tests/test_firefight_wavehud.py"""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PACK = ROOT / "assets_build" / "menu" / "fonts.pak"
CC = shutil.which(os.environ.get("CC", "gcc")) or shutil.which("cc")


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


def body(src, name):
    m = re.search(r"^static [^\n]*\b" + re.escape(name) + r"\([^\n]*\{\n(.*?)^\}", src, re.S | re.M)
    assert m, name
    return m.group(1)


@unittest.skipUnless(CC and PACK.exists(), "needs a compiler and assets_build/menu/fonts.pak")
class Host(unittest.TestCase):
    def test_plate_and_markers(self):
        with tempfile.TemporaryDirectory() as t:
            exe = Path(t) / "t.exe"
            subprocess.run([CC, "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/firefight_wavehud_test.c"), str(ROOT / "src/menu_widgets.c"), str(ROOT / "src/lang.c"), str(ROOT / "src/font.c"), str(ROOT / "src/controls.c"), "-o", str(exe), "-lm"], check=True)
            out = subprocess.run([str(exe), str(PACK)], capture_output=True, text=True)
        self.assertEqual(out.returncode, 0, out.stdout)
        self.assertIn("firefight_wavehud_test: ok", out.stdout)


class Pins(unittest.TestCase):
    def test_the_plate_is_always_drawn(self):
        level = read("src/level.c")
        hud = body(level, "firefight_hud")
        self.assertIn("firefight_wave_plate_draw();", hud)
        self.assertLess(hud.index("if (ff.report_on) {"), hud.index("firefight_wave_plate_draw();"))
        for old in ('"WAVE 1 IN %d"', '"ENEMIES %u    SCORE'):
            self.assertNotIn(old, level)   # the old two lines are gone: one plate, every state
        plate = body(level, "firefight_wave_plate_draw")
        for needle in ("fwh_lines(d, left,", "fwh_draw_plate(s,", "fwh_marks(&v, d, left, e, n, marks)", "campaign_spawn_alive(&campaign, a->id)", "ff_is_bot_id(a->id)", "fhit_triangle(a, 3.0f"):
            self.assertIn(needle, plate, needle)
        header = read("src/firefight_wavehud.h")
        for state in ("FF_DIR_PRE", "FF_DIR_BREAK", "FF_DIR_VICTORY"):
            self.assertIn(state, header)
        self.assertIn("#define FWH_LAST_MAX 3", header)

    def test_hold_b(self):
        level, chat = read("src/level.c"), read("src/firefight_chat.h")
        call = level.index("firefight_chat_input(&cin,scheme_map,dt,&ff_start_tap)")
        self.assertLess(call, level.index("controls_eval(scheme_map,"))   # B is taken out of the pad before the game reads it
        inp = body(level, "firefight_chat_input")
        for needle in ("ffc_bhold_update(&ff_bhold, &in->pad, wb && !typing && !busy, dt, FF_WHEEL_HOLD_S)", "ffc_wheel_b(map)", "const uint32_t raw_pad = in->pad;", "edges = raw_pad & ~pad_prev"):
            self.assertIn(needle, inp, needle)
        self.assertIn("static inline int ffc_wheel_b(const controls_map_t *map)", chat)
        self.assertIn("static inline int ffc_bhold_update(", chat)
        self.assertNotIn("kos.h", chat)

    def test_the_keyboard_is_found_and_said(self):
        level = read("src/level.c")
        hint = body(level, "firefight_chat_hint_draw")
        self.assertIn("ffc_chat_keyboard_line(ff_keyboard_port, kb, sizeof(kb));", hint)
        self.assertIn("ff_keyboard_seen && ff_keyboard_port >= 0", hint)
        self.assertIn('printf("FIREFIGHT chat: T / Enter pressed, the typing line did not open', level)   # for the next boot
        # no scheme-specific path takes the keys: the typing reads cin.keys whatever the scheme is
        inp = body(level, "firefight_chat_input")
        typing = inp[inp.index("ffc_type_update("):inp.index("ffc_type_update(") + 120]
        self.assertNotIn("scheme", typing)

    def test_docs(self):
        readme, controls = " ".join(read("docs/GAME_GUIDE.md").split()), " ".join(read("docs/CONTROLS.md").split())
        layout = " ".join(read("docs/archive/ui/MENU_LAYOUT.md").split()) if (ROOT / "docs/archive/ui/MENU_LAYOUT.md").exists() else ""
        for word in ("WAVE PLATE", "three enemies or fewer", "HOLD B: CHAT WHEEL", "KEYBOARD ON PORT B: PRESS T TO CHAT", "a quick tap of B is still the melee"):
            self.assertIn(word, readme, word)
        self.assertIn("B where B is only the melee button", controls)
        if layout:
            self.assertIn("OUTPOST FIREFIGHT WAVE PLATE", layout)
        for doc in (readme, controls) + ((layout,) if layout else ()):
            for secret in ("Itagaki", "jiggle", "Halo 2 Chief"):
                self.assertNotIn(secret, doc)


if __name__ == "__main__":
    unittest.main()
