"""Gouache 2026-11-14 (OUTPOST profile backstory rows): the panel's two-line rows (src/menu_draw.c panel_row) draw the label alone on line 1 at full size and the value on line 2, right-aligned
at PANEL_VALUE_R, never cut, in both themes (tests/panel_two_line_test.c with the real fonts), and the EN / PT / RU backstory rows are measured with the Saira faces (English must fit; PT and
RU over their room are printed for the translator to re-fit)."""
import json
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MENU = ROOT / "assets_build" / "menu"
MSYS_GCC = Path("C:/msys64/mingw64/bin/gcc.exe")
SOURCES = ("menu_draw.c", "menu_widgets.c", "font.c", "menu.c", "lang.c", "controls.c", "map.c", "video_costs.c")


def backstory_rows():
    """[(label, [values])] of the five backstory rows (src/outpost_persona.h)."""
    text = (ROOT / "src" / "outpost_persona.h").read_text(encoding="utf-8", errors="replace")
    titles = re.search(r"opx_backstory_title\[OPX_BACKSTORY\] = \{([^}]*)\}", text).group(1)
    options = re.search(r"opx_backstory_option\[OPX_BACKSTORY\]\[OPX_B_OPTIONS\] = \{(.*?)\n\};", text, re.S).group(1)
    labels = re.findall(r'"([^"]*)"', titles)   # the texts hold no escaped quote
    rows = [re.findall(r'"([^"]*)"', line) for line in re.findall(r"\{([^{}]*)\}", options)]
    assert len(labels) == len(rows) == 5, (labels, rows)
    return list(zip(labels, rows))


def table(lang):
    path = ROOT / "src" / f"lang_{lang}.json"
    return {e["text"]: e["tr"] for e in json.loads(path.read_text(encoding="utf-8"))["strings"]}


class PanelTwoLine(unittest.TestCase):
    def test_layout_and_widths(self):
        cc = shutil.which(os.environ.get("CC", "gcc")) or (str(MSYS_GCC) if MSYS_GCC.exists() else None)
        inc = ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"
        if not cc:
            self.skipTest("no host gcc")
        if not (MENU / "fonts.pak").exists() or not (MENU / "dossier_fonts.pak").exists() or not (MENU / "dossier_fonts_ru.pak").exists():
            self.skipTest("needs the font paks (python tools/assets/convert_fonts.py)")
        self.assertTrue((inc / "sh4zam/shz_sh4zam.h").exists(), "third_party/SH4DER-PVR/third_party/sh4zam is missing: the host tests need it")
        env = dict(os.environ)
        env["PATH"] = str(Path(cc).parent) + os.pathsep + env.get("PATH", "")
        langs = {"en": {}, "pt": table("pt"), "ru": table("ru")}
        with tempfile.TemporaryDirectory() as tmp:
            rows = Path(tmp) / "rows.tsv"
            codepage = {"en": "latin-1", "pt": "latin-1", "ru": "cp1251"}   # the game's single-byte code pages (tools/lang_strings.py CODEPAGES): UTF-8 bytes would be measured as two glyphs a letter
            with rows.open("wb") as handle:
                for lang, tr in langs.items():
                    for label, values in backstory_rows():
                        for value in values:
                            handle.write(f"{lang}\t{tr.get(label, label)}\t{tr.get(value, value)}\n".encode(codepage[lang]))
            exe = Path(tmp) / "panel_two_line_test.exe"
            subprocess.run([cc, "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(inc), str(ROOT / "tests/panel_two_line_test.c"),
                            *[str(ROOT / "src" / s) for s in SOURCES], "-o", str(exe), "-lm"], check=True, env=env)
            run = subprocess.run([str(exe), str(MENU / "fonts.pak"), str(MENU / "dossier_fonts.pak"), str(MENU / "dossier_fonts_ru.pak"), str(rows)],
                                 capture_output=True, text=True, env=env, encoding="utf-8", errors="replace")
        print(run.stdout.strip())
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("panel_two_line_test: ok", run.stdout)


if __name__ == "__main__":
    unittest.main()
