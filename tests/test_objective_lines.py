"""#305: the pause OBJECTIVE text. hud_game.c objective_lines joins '|n' continuation lines and drops the bullets; menu_draw.c card_extra_wrapped wraps each line."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HUD = (ROOT / "src" / "hud_game.c").read_text(encoding="utf-8", errors="replace")
DRAW = (ROOT / "src" / "menu_draw.c").read_text(encoding="utf-8", errors="replace")

CASES = [
    # a30 dia_evade (hmt 2831): the » bullets arrive as '>' and '|n' as '\n' (hud_game.c to_ascii)
    (">> Evade the Covenant patrols\n    searching for you\n> Head for higher ground\n> Search for others",
     "Evade the Covenant patrols searching for you\nHead for higher ground\nSearch for others"),
    # d20: one bullet, a continuation line
    (">> Get out of the ship by jumping,\n    and find another route in", "Get out of the ship by jumping, and find another route in"),
    (">> Find a way into the control room", "Find a way into the control room"),
    ("> Follow Cortana's directions back\n    to the control room\n", "Follow Cortana's directions back to the control room"),
    ("", ""),
]


class ObjectiveLines(unittest.TestCase):
    def test_wired(self):
        self.assertIn("objective_lines(out);", HUD)
        self.assertIn("c.extra_lines = 1;", DRAW)
        self.assertIn("card_extra_wrapped", DRAW)
        body = DRAW[DRAW.index("static int card_extra_wrapped"):DRAW.index("#define CARD_EXTRA_OF")]
        self.assertIn("mw_cap_height(MW_FONT_SMALL, p)", body)       # one scale for ALL the bullet lines (review: each line fitted alone could start below the panel foot)
        self.assertIn("(bottom - y) / pitch + 1 - row", body)        # lines past bottom are cut, never drawn over the footer
        self.assertNotIn("mw_wrap_fit(", body)
        self.assertNotIn("p[0] == '>'", HUD)   # the old first-bullet strip is inside objective_lines now

    def test_text(self):
        gcc = shutil.which("gcc") or shutil.which("cc")
        if not gcc:
            self.skipTest("no host C compiler")
        match = re.search(r"static void objective_lines\(char \*s\) \{.*?\n\}\n", HUD, re.S)
        self.assertIsNotNone(match)
        lines = ["#include <stdio.h>", match.group(0), "int main(void) {", "  char b[256];"]
        for src, _ in CASES:
            lines.append('  snprintf(b, sizeof b, "%s", ' + '"' + src.replace("\n", "\\n") + '"); objective_lines(b); printf("[%s]\\n", b);')
        lines.append("  return 0; }")
        with tempfile.TemporaryDirectory() as tmp:
            c, exe = Path(tmp) / "t.c", Path(tmp) / "t.exe"
            c.write_text("\n".join(lines) + "\n", encoding="utf-8")
            env = dict(os.environ, PATH=str(Path(gcc).parent) + os.pathsep + os.environ.get("PATH", ""))   # MinGW: cc1 and its DLLs sit beside gcc
            built = subprocess.run([gcc, "-O1", "-o", str(exe), str(c)], capture_output=True, text=True, env=env)
            self.assertEqual(built.returncode, 0, built.stderr)
            out = subprocess.run([str(exe)], capture_output=True, text=True).stdout
        self.assertEqual(out, "".join("[%s]\n" % want for _, want in CASES))


if __name__ == "__main__":
    unittest.main()
