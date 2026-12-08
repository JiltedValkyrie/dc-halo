"""FIREFIGHT's BOT CHAT engine (src/firefight_chat.h, firefight_chat_data.h, firefight_bots.h): the C host test with the real fonts (normaliser, intent table, orders and answers, the no-repeat
picker, cooldowns, the typing path, the wheel, the drawing) and a few source pins. A Halo: DCE DEPARTURE, not OpenCE. Run: python tests/test_firefight_chat.py"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PACK = ROOT / "assets_build" / "menu" / "fonts.pak"
CC = shutil.which(os.environ.get("CC", "gcc")) or shutil.which("cc")


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


@unittest.skipUnless(CC and PACK.exists(), "needs a compiler and assets_build/menu/fonts.pak")
class Host(unittest.TestCase):
    def test_the_engine(self):
        with tempfile.TemporaryDirectory() as t:
            exe = Path(t) / "t.exe"
            subprocess.run([CC, "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/firefight_chat_test.c"), str(ROOT / "src/menu_widgets.c"), str(ROOT / "src/lang.c"), str(ROOT / "src/font.c"), str(ROOT / "src/controls.c"), "-o", str(exe), "-lm"], check=True)
            out = subprocess.run([str(exe), str(PACK)], capture_output=True, text=True)
        self.assertEqual(out.returncode, 0, out.stdout)
        self.assertIn("firefight_chat_test: ok", out.stdout)

    def test_the_language(self):   # F2: a bot line in the player's language before the OUTPOST swaps; PT sir word; Chief by the English line; letters kept
        sys.path.insert(0, str(ROOT / "tools"))
        import lang_strings as ls
        pairs = [("Following, sir!", "Seguindo, senhor!"), ("Hi, sir!", "Senhor, oi!"), ("Chief's down. Cover!", "O Chief caiu. Cobre!"),
                 ("I trained with the Chief.", "Treinei com o Chief."), ("Health's low, Chief!", "Saúde baixa, Chief!")]
        rows = [{"text": en, "files": [], "blob": "F"} for en, _ in pairs]
        with tempfile.TemporaryDirectory() as t:
            table, exe = Path(t) / "pt_ff.lang", Path(t) / "t.exe"
            table.write_bytes(ls.bake(rows, {"lang": "pt-br", "strings": [{"text": en, "tr": tr} for en, tr in pairs]}, blob="F"))
            subprocess.run([CC, "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/firefight_chat_lang_test.c"), str(ROOT / "src/menu_widgets.c"), str(ROOT / "src/font.c"), str(ROOT / "src/controls.c"),
                            "-o", str(exe), "-lm"], check=True)
            out = subprocess.run([str(exe), str(table)], capture_output=True, text=True)
        self.assertEqual(out.returncode, 0, out.stdout)
        self.assertIn("firefight_chat_lang_test: ok", out.stdout)


class Pins(unittest.TestCase):
    def test_codex_looks_up_the_field_then_wraps(self):   # F2: a codex field is one key; its wrapped lines are pieces (raw), a field title its own key
        menu = read("src/menu_draw.c")
        wrap = menu[menu.index("static int codex_wrap("):]
        wrap = wrap[:wrap.index("\n}\n")]
        self.assertIn("const char *at = LT(text);\n    lang_raw++;", wrap)
        self.assertIn("lang_raw--;\n    return count;", wrap)
        self.assertIn("if (!l->kind) lang_raw++;", menu)
        self.assertEqual(menu.count("codex_draw_line(s, "), 3)

    def test_no_heap_no_io_no_texture(self):
        header = re.sub(r"/\*.*?\*/", "", read("src/firefight_chat.h"), flags=re.S)
        for word in ("malloc", "fopen", "pvr_", "texture", "bitmap", "printf(\"", "socket", "http"):
            self.assertNotIn(word, header, word)   # no heap, no file, no network, no art: the chat is a table and a ring

    def test_the_orders_are_d2s_layout(self):
        data = read("src/firefight_chat_data.h")
        self.assertIn("#define FFB_ORDERS_DEFINED 1", data)
        self.assertIn("uint8_t follow, stance, vehicle;", data)
        self.assertIn("float revive_first_until;", data)
        allies = read("src/firefight_allies.h")
        self.assertIn("ffb_orders_t orders[FFA_BOTS]", allies)   # the bots' side reads what the chat sets

    def test_the_table_is_data_in_one_place(self):
        data = read("src/firefight_chat_data.h")
        self.assertEqual(len(re.findall(r"^    \{ FFI_", data, flags=re.M)), 21)   # one rule per intent but UNKNOWN and NONE
        for phrase in ("get close", "cover me", "go away", "help me", "pick me up", "gunner", "get out"):
            self.assertIn(phrase, data)
        self.assertEqual(re.sub(r"/\*.*?\*/", "", read("src/firefight_chat.h"), flags=re.S).count("get close"), 0)   # no phrase is written in the engine

    def test_no_private_words(self):
        for path in ("src/firefight_chat.h", "src/firefight_chat_data.h", "src/firefight_bots.h"):
            text = read(path)
            for word in ("Itagaki", "jiggle", "Halo 2 Chief"):
                self.assertNotIn(word, text, path)


if __name__ == "__main__":
    unittest.main()
