"""OUTPOST FIREFIGHT page, PLAYERS row (menu.h menu_ff_bots_seated, menu.c, menu_draw.c): never more players than the recruited bots in the ROSTER seats, and the note names only those bots.
Host test with the real fonts (tests/outpost_players_test.c: 0, 1, 2 and 3 seated bots, a stored 4, a recruit who is not seated) and the wiring pins. Run: python tests/test_outpost_players.py"""
import os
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


def sh4zam_include():
    for candidate in (ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include", Path(os.environ.get("SH4ZAM", "")) / "include"):
        if (candidate / "sh4zam/shz_sh4zam.h").exists():
            return candidate
    return None


class Players(unittest.TestCase):
    @unittest.skipUnless(CC and PACK.exists() and sh4zam_include(), "needs a compiler, SH4ZAM and assets_build/menu/fonts.pak")
    def test_host(self):
        with tempfile.TemporaryDirectory() as t:
            exe = Path(t) / "t.exe"
            subprocess.run([CC, "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(sh4zam_include()), str(ROOT / "tests/outpost_players_test.c"),
                            *[str(ROOT / "src" / s) for s in ("menu_draw.c", "menu_widgets.c", "font.c", "menu.c", "lang.c", "controls.c", "map.c", "video_costs.c")], "-o", str(exe), "-lm"], check=True)
            out = subprocess.run([str(exe), str(PACK)], capture_output=True, text=True)
        self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
        self.assertIn("outpost_players_test: ok", out.stdout)

    def test_wiring(self):
        header, menu, draw = read("src/menu.h"), read("src/menu.c"), read("src/menu_draw.c")
        self.assertIn("static inline unsigned menu_ff_bots_seated(", header)
        self.assertIn("ops_id_recruited(&m->op, id)", header)   # a recruited roster bot, or a kept friend (the Friend ID: ids 21..28)
        self.assertIn("menu_ff_players_max(m) > 1u", menu)
        self.assertIn("(now % top) + 1u", menu)
        self.assertIn("menu_ff_players_of(m, ffa_players_from_flags(m->ff_table.flags))", draw)
        self.assertIn('bots == 1u ? "you and %u bot: " : "you and %u bots: ", bots', draw)   # a whole phrase per count (6bb7199d, Parity: Russian agrees by number)
        self.assertIn("c.option_count = (int)top;", draw)
        self.assertIn("rate_value[12], players_note[200];", draw)   # the card reads the note after the row's block closed: function scope (tests/test_menu_scope.py checks every buffer)
        self.assertEqual(draw.count("players_note[200]"), 1)
        note = draw[draw.index("if (OUTPOST_RELEASE) {   /* OUTPOST: only the bots she has recruited"):][:1500]
        self.assertNotIn("QUILL", note)   # no name is written into the OUTPOST note: the roster row's callsign is
        self.assertIn("opr_rows[ids[i] < OPS_ROSTER ? ids[i] : 0].callsign", note)   # a friend (id 21..28) is named from the save: ops_import_name
        for word in (" wu", "triangle", " tris"):
            self.assertNotIn(word, note)
        if (ROOT / "docs/archive/ui/MENU_LAYOUT.md").exists():
            self.assertIn("recruited bots seated on ROSTER", read("docs/archive/ui/MENU_LAYOUT.md"))
        self.assertIn("the recruited bots in your ROSTER seats", read("docs/GAME_GUIDE.md"))


if __name__ == "__main__":
    unittest.main()
