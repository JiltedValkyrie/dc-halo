"""OUTPOST TALK page engine (Halo: DCE DEPARTURE; docs/plans/OUTPOST.md 3.5): src/outpost_talk.c with the real lines image (tools/assets/outpost_lines.py), on the host, and the wiring pins."""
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
    for candidate in (ROOT / "third_party/sh4zam/include", Path(os.environ.get("SH4ZAM", "")) / "include"):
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
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(inc), str(ROOT / "tests/outpost_talk_test.c"),
                            *[str(ROOT / "src" / s) for s in ("outpost_talk.c", "menu.c", "controls.c", "map.c")], "-lm", "-o", str(exe)], check=True)
            result = subprocess.run([str(exe), str(image)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("outpost_talk_test: ok", result.stdout)

    def test_wiring(self):
        header, menu, draw, main = read("src/menu.h"), read("src/menu.c"), read("src/menu_draw.c"), read("src/main.c")
        self.assertIn("PAGE_OP_CODEX, PAGE_OP_TALK", header)
        self.assertIn("m->page = PAGE_OP_CODEX; m->cdx_row = 0; m->cdx_scroll = 0;", menu)
        self.assertIn("outpost_talk_open(m, m->cdx_row);", menu)
        self.assertIn("outpost_talk_pick(m)", menu)
        self.assertIn("if (outpost_talk_close) outpost_talk_close();", menu)
        self.assertIn("static void page_op_codex(", draw)
        self.assertIn("static void page_op_talk(", draw)
        self.assertIn("case PAGE_OP_TALK: return OM_TALK;", main)
        self.assertIn("outpost_talk_new_run", main)
        talk = read("src/outpost_talk.h")
        self.assertEqual(talk.count("__attribute__((weak))"), 4)   # the menu host tests link menu.c without outpost_talk.c
        self.assertIn("TALK (O8", read("docs/MENU_LAYOUT.md"))
        self.assertIn("PAGE_OP_STORY, PAGE_OP_REWARD", header)
        self.assertIn("m->launch_level = 11;", menu)
        self.assertIn("m->launch_level = 12;", menu)
        self.assertIn("else if(action==11)", main)
        self.assertIn("else if(action==12)", main)
        self.assertIn("level_outpost_reader_doc(&menu.video,&story_doc.doc", main)
        self.assertIn("menu.op.flags|=OPS_F_INTRO_SEEN;", main)
        self.assertIn("menu.page=PAGE_OP_REWARD;", main)
        self.assertIn("static void page_op_story(", draw)
        self.assertIn("static void page_op_reward(", draw)
        self.assertIn("**STORY** (the hub", read("README.md"))
        self.assertIn("**CODEX** (the hub's fourth row)", read("README.md"))


if __name__ == "__main__":
    unittest.main()
