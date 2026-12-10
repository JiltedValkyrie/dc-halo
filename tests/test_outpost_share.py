"""OUTPOST Friend ID (docs/archive/outpost/OUTPOST_SHARE_CODE.md): the host test of the codec src/outpost_share.h and of the icon src/outpost_import_icon.h, and the source and doc pins of the PROFILE row, the IMPORT page and the ROSTER rows
(the menu behaviour itself is walked by tests/menu_test.c via tests.test_hud, drawn by tests/menu_draw_test.c via tests.test_fonts and tests/menu_overlap_test.c)."""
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


class OutpostShareCodec(unittest.TestCase):
    def test_host(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("needs a compiler")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "t.exe"
            subprocess.run([cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/outpost_share_test.c"), "-o", str(exe)], check=True)
            result = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("outpost_share_test: ok", result.stdout)

    def test_departure_label(self):
        header = read("src/outpost_share.h")
        self.assertIn("DEPARTURE", header)
        self.assertIn("NOT OpenCE", header)
        self.assertIn("DEPARTURE", read("tests/outpost_share_test.c"))

    def test_alphabet_and_length(self):
        header = read("src/outpost_share.h")
        match = re.search(r'opsh_alphabet\[65\] = "([^"]*)"', header)
        self.assertIsNotNone(match)
        alphabet = match.group(1)
        self.assertEqual(len(alphabet), 64)
        self.assertEqual(len(set(alphabet)), 64)
        self.assertEqual(alphabet, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/")
        self.assertIn("#define OPSH_SYMBOLS 8 ", header)
        self.assertIn("#define OPSH_TEXT_LEN 9 ", header)
        self.assertIn("#define OPSH_TAG_VALUES 1923408u", header)
        self.assertIn("#define OPSH_CRC_POLY 0x080Fu", header)
        self.assertIn("#define OPSH_CRC_INIT 0x", header)

    def test_error_enum_order(self):
        header = read("src/outpost_share.h")
        names = re.findall(r"\b(OPSH_OK|OPSH_E_INCOMPLETE|OPSH_E_CHECK|OPSH_E_BAD|OPSH_E_BANNED|OPSH_E_DUPLICATE)\b", header[header.index("enum { OPSH_OK"):header.index("/* ---- symbols")])
        seen = []
        for name in names:
            if name not in seen:
                seen.append(name)
        self.assertEqual(seen, ["OPSH_OK", "OPSH_E_INCOMPLETE", "OPSH_E_CHECK", "OPSH_E_BAD", "OPSH_E_BANNED", "OPSH_E_DUPLICATE"])

    def test_banned_refusal_is_wired(self):
        header = read("src/outpost_share.h")
        self.assertGreaterEqual(header.count("oc_allowed"), 2)   # encoder and decoder
        self.assertIn("static inline int opsh_import(", header)   # the importer wrapper

    def test_no_local_paths(self):
        from tests.test_no_local_paths import PATTERNS
        for path in ("src/outpost_share.h", "src/outpost_import_icon.h", "tests/outpost_share_test.c", "tests/outpost_import_icon_test.c", "tests/test_outpost_share.py", "docs/archive/outpost/OUTPOST_SHARE_CODE.md"):
            if not (ROOT / path).exists():
                continue
            for lineno, line in enumerate(read(path).splitlines(), 1):
                for name, pattern in PATTERNS:
                    self.assertIsNone(pattern.search(line), f"{path}:{lineno} {name}")


def plan_icon_art():
    """the 10 x 10 ASCII block of section 5 of the plan: the first ten cells of each of its ten lines"""
    text = read("docs/archive/outpost/OUTPOST_SHARE_CODE.md")
    start = text.index("## 5. The imported icon")
    block = re.search(r"```\n((?:[.#>]{10}[^\n]*\n){10})```", text[start:])
    assert block, "the icon art block is not in the plan"
    return [line[:10] for line in block.group(1).splitlines()]


def menu_function(source, signature):
    """the text of one C function (from its signature line to the closing brace at column 0)"""
    start = source.index(signature)
    end = source.index("\n}\n", start)
    return source[start:end]


class OutpostShareIcon(unittest.TestCase):
    def test_host(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("needs a compiler")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "t.exe"
            subprocess.run([cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/outpost_import_icon_test.c"), "-o", str(exe)], check=True)
            result = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("outpost_import_icon_test: ok", result.stdout)
            rows = [line[4:] for line in result.stdout.splitlines() if line.startswith("ROW ")]
            if (ROOT / "docs/archive/outpost/OUTPOST_SHARE_CODE.md").exists():
                self.assertEqual(rows, plan_icon_art())   # what the 9 rects draw is the art she approved

    def test_rect_table_is_the_plan_art(self):
        header = read("src/outpost_import_icon.h")
        self.assertIn("DEPARTURE", header)
        table = re.search(r"opi_shape\[OPI_SHAPE_N\] = \{(.*?)\n\};", header, re.S).group(1)
        rects = [tuple(int(n) for n in m.groups()) for m in re.finditer(r"\{ (\d+), (\d+), (\d+), (\d+), (\d+) \}", table)]
        self.assertEqual(len(rects), 9)
        grid = [["."] * 10 for _ in range(10)]
        for x, y, w, h, c in rects:
            for yy in range(y, y + h):
                for xx in range(x, x + w):
                    self.assertEqual(grid[yy][xx], ".")
                    grid[yy][xx] = ">" if c else "#"
        if (ROOT / "docs/archive/outpost/OUTPOST_SHARE_CODE.md").exists():
            self.assertEqual(["".join(row) for row in grid], plan_icon_art())
        self.assertIn("#define OPI_QUADS 11", header)
        self.assertIn("0xff60c8ffu", header)
        self.assertIn("0xffe8eef4u", header)
        self.assertIn("0xff0a1018u", header)


class OutpostSharePages(unittest.TestCase):
    """the PROFILE row, the IMPORT page, the ROSTER rows and the docs"""

    def test_departure_label_in_the_new_menu_code(self):
        self.assertIn("Halo: DCE DEPARTURE", read("src/menu.h"))
        menu = read("src/menu.c")
        self.assertIn("IMPORT (OUTPOST Friend ID, a Halo: DCE DEPARTURE", menu)   # the comment above the page code names it
        self.assertIn("Halo: DCE DEPARTURE", read("src/menu_draw.c"))

    def test_player_strings(self):
        draw = read("src/menu_draw.c")
        for text in ("CODE NOT COMPLETE", "CHECK FAILED: LOOK AGAIN AT THE CODE", "CODE NOT RECOGNISED", "ALREADY IN YOUR SQUAD: "):
            self.assertIn('"' + text, draw)
            self.assertLessEqual(len(text) + (len("XK7Q-BZ") if text.endswith(": ") else 0), 38)   # a refusal line fits the 38 character rule
        # a banned or reserved TAG reads as an unknown code: the page is not an oracle for the word list
        function = menu_function(draw, "static const char *import_error_text(")
        self.assertNotIn("OPSH_E_NEWER", function)
        self.assertNotIn("case OPSH_E_BANNED", function)
        self.assertIn("default: return \"CODE NOT RECOGNISED\"", function)

    def test_no_units_or_triangles_in_the_new_text(self):
        draw = read("src/menu_draw.c")
        for name in ("static void page_op_import(", "static void page_op_roster(", "static const char *import_error_text("):
            body = menu_function(draw, name)
            strings = " ".join(re.findall(r'"((?:[^"\\]|\\.)*)"', body))
            self.assertIsNone(re.search(r"\bwu\b|triangle|\btris\b|\bverts?\b|vertices", strings, re.I), name)
        profile = menu_function(draw, "static void page_op_profile(")
        self.assertIsNone(re.search(r"\bwu\b|triangle|\btris\b", " ".join(re.findall(r'"((?:[^"\\]|\\.)*)"', profile)), re.I))

    def test_banned_refusal_is_in_the_code_and_the_plan(self):
        self.assertIn("oc_allowed", read("src/outpost_share.h"))
        self.assertIn("oc_allowed", read("src/outpost_save.h"))
        if (ROOT / "docs/archive/outpost/OUTPOST_SHARE_CODE.md").exists():
            plan = read("docs/archive/outpost/OUTPOST_SHARE_CODE.md")
            self.assertNotIn("No TAG is banned", plan)
            self.assertNotIn("1,679,616", plan)
            self.assertNotIn("SHARE CODE row", plan)
            self.assertNotIn("ROSTER > YOU", plan)
            self.assertNotIn("[START] DONE", plan)
            self.assertIn("1,923,408", plan)
            self.assertIn("OPSH_E_BANNED", plan)
            self.assertIn("## Status", plan)
            self.assertIn("**not booted**", plan)

    def test_friend_id_row_only_when_made(self):
        menu_h, menu_c, draw = read("src/menu.h"), read("src/menu.c"), read("src/menu_draw.c")
        self.assertRegex(menu_h, r"PROFILE_TAG, PROFILE_FRIEND, PROFILE_COLOUR")   # directly under TAG
        self.assertIn("static inline int menu_profile_row_shown(", menu_h)
        self.assertIn("OPS_F_CREATED", re.search(r"menu_profile_row_shown\(const menu_t \*m, int row\) \{[^\n]*", menu_h).group(0))
        self.assertIn("menu_profile_row_shown", menu_c)
        self.assertIn("m->profile_row == PROFILE_FRIEND) return MENU_SILENT", menu_c)   # read only
        profile = menu_function(draw, "static void page_op_profile(")
        self.assertIn("menu_profile_row_shown(m, i)", profile)   # the list is built from the rows that exist
        self.assertIn("friend_ok = made &&", profile)
        self.assertIn("opsh_encode_ops", profile)
        # nothing of the FRIEND ID or a code is said on the creation rows' cards
        for row in ("PROFILE_TAG", "PROFILE_COLOUR", "PROFILE_GENDER", "PROFILE_INTERESTS", "PROFILE_ROMANCE", "PROFILE_RANDOM", "PROFILE_ID"):
            card = re.search(r"row == %s\) \{(.*?)\n    \} else" % row, profile, re.S)
            self.assertIsNotNone(card, row)
            self.assertIsNone(re.search(r"FRIEND|CODE", card.group(1)), row)
        self.assertIn("row != PROFILE_FRIEND", profile)   # the made-dim does not apply to it

    def test_friend_card_words(self):
        draw = read("src/menu_draw.c")
        for text in ("Your code. A friend types it in ROSTER, IMPORT", "Your progress is never shared."):
            self.assertIn(text, draw)

    def test_roster_and_import_wiring(self):
        menu_h, menu_c, draw, main = read("src/menu.h"), read("src/menu.c"), read("src/menu_draw.c"), read("src/main.c")
        self.assertIn("PAGE_OP_BRIEFING, PAGE_OP_IMPORT, PAGE_OP_FIELDOPS, PAGE_OP_ROSTER_NOTE, PAGE_OP_SQUAD_ASK, PAGE_AUDIO, PAGE_CONSOLE, PAGE_DEBUG } menu_page_t;", menu_h)
        self.assertIn("static inline unsigned menu_op_roster_rows(", menu_h)
        self.assertIn("if (m->page == PAGE_OP_IMPORT) return import_page(m, pressed, movement);", menu_c)
        self.assertLess(menu_c.index("return import_page(m, pressed, movement)"), menu_c.index("if (m->page == PAGE_TITLE) return MENU_SILENT;"))   # before the general B
        self.assertIn("case PAGE_OP_IMPORT: page_op_import(&p, m); return 1;", draw)
        self.assertIn("menu.page != PAGE_OP_IMPORT", main)   # the VMU write waits while the page is open
        self.assertIn("case PAGE_OP_ROSTER: case PAGE_OP_IMPORT: return OM_ROSTER;", main)
        self.assertIn("#define LIST_ROWS_MAX 48", draw)
        self.assertIn("opi_draw(", draw)
        self.assertIn("#include \"outpost_import_icon.h\"", draw)
        self.assertIn("obase_can_recruit(m->op.base, ops_recruited(&m->op))", menu_c)

    def test_docs_say_it_in_player_words(self):
        guide, controls = read("docs/GAME_GUIDE.md"), read("docs/CONTROLS.md")
        layout = read("docs/archive/ui/MENU_LAYOUT.md") if (ROOT / "docs/archive/ui/MENU_LAYOUT.md").exists() else ""
        self.assertIn("**FRIEND ID**", guide)
        self.assertIn("ROSTER, IMPORT", guide)
        self.assertIn("**ROSTER** lists 21 people", guide)
        self.assertIn("FRIEND ID row under the callsign", controls)
        if layout:
            self.assertIn("PAGE_OP_IMPORT", layout)
            self.assertIn("PROFILE_FRIEND", layout)
            self.assertIn("PROFILE (O4", layout)
        readme = read("README.md")
        for word in ("FRIEND ID", "IMPORT"):
            self.assertNotIn(word, readme)   # the README stays short (AGENTS.md): the menus and the guide say it
        for path, text in (("docs/GAME_GUIDE.md", guide),):
            start = text.index("After the 21 people the list shows the **friends**")
            part = text[start:start + 2600]
            self.assertIsNone(re.search(r"\bwu\b|triangle", part, re.I), path)


if __name__ == "__main__":
    unittest.main()
