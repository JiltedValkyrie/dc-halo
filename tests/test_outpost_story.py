"""OUTPOST's story texts (Halo: DCE DEPARTURE, not OpenCE): the tool (tools/assets/outpost_story.py: parse, check, pack), the loader (src/outpost_story.h) on the host with the real fonts
(tests/outpost_story_test.c: a hand written fixture file for the loader, the real texts for the widths and the coverage) and pins (the opening is the one in outpost_intro_text.c, no
word a public text must not carry, the staging of outpost_story.bin). Run: python tests/test_outpost_story.py"""
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PACK = ROOT / "assets_build" / "menu" / "fonts.pak"
CC = shutil.which(os.environ.get("CC", "gcc")) or shutil.which("cc")
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import outpost_story as ost  # noqa: E402

FIXTURE = """# a hand written file for the loader's test
@doc 0 OPENING
H THE FIRST
-
N Hello, {TAG}.
@doc 6 SALT PAN / FORERUNNER
@unlock 5
H DEBRIEF
N Held.
@doc 25 THE ENDING
@unlock 21 22 23
N It is done.
@brief LANDFALL
L OUTPOST CALLING.
L HOLD THE FIELD FOR
L TEN WAVES.
@debrief LANDFALL COVENANT
L THE FIELD HELD.
L MOVE ON.
"""


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


class Tool(unittest.TestCase):
    def pack_text(self, text):
        with tempfile.TemporaryDirectory() as t:
            (Path(t) / "a.txt").write_text(text, encoding="utf-8")
            return ost.pack(ost.load(t))

    def test_round_trip(self):
        blob = self.pack_text(FIXTURE)
        magic, entries, lines, pool = struct.unpack_from("<4sHHI", blob)
        self.assertEqual((magic, entries, lines), (b"OST1", 5, 11))
        self.assertEqual(pool, 12 + 16 * 5 + 4 * 11)
        kinds = [(blob[12 + 16 * i], blob[13 + 16 * i]) for i in range(5)]
        self.assertEqual(kinds, sorted(kinds))

    def test_rejects(self):
        bad = ["N before any doc", "@doc 99 TITLE\nN x", "@doc 1 " + "T" * 25 + "\nN x", "@doc 1 T\nN " + "x" * 35, "@doc 1 T\nX no kind", "@doc 1 T\nN café", "@doc 1 T\nN {WHO}",
               "@doc 1 T\n@unlock 24\nN x", "@doc 1 T\n@unlock x\nN x", "@doc 1 T\nN Chief, move.", "@doc 1 T\nN x\n@doc 1 T\nN y", "@doc 1 T", "@brief NOWHERE\nL a\nL b\nL c",
               "@brief LANDFALL\nL a\nL b", "@brief LANDFALL\nL " + "x" * 39 + "\nL b\nL c", "@debrief LANDFALL MARS\nL a\nL b", "@debrief LANDFALL FLOOD\nL a", "@brief LANDFALL\nN x\nL b\nL c",
               "@unlock 3\nN x"]
        for text in bad:
            with self.assertRaises(ost.StoryError, msg=text):
                self.pack_text(text)

    def test_accepts(self):
        for text in ["@doc 1 T\nN the Chief walked", "@doc 1 T\nN {TAG} and {SIR}", "@doc 1 T\nN " + "x" * 34, "@doc 1 T\nN The Master Chief is missing.", "@doc 1 T\nH A\n-\nN b"]:
            self.assertTrue(self.pack_text(text), text)

    def test_ids(self):
        self.assertEqual(ost.report_id("LANDFALL", "FLOOD"), 1)
        self.assertEqual(ost.report_id("TERMINUS", "FORERUNNER"), 24)
        self.assertEqual(ost.contract_bit("SALT PAN", "FORERUNNER"), 5)
        self.assertEqual(ost.DOC_ENDING, 25)


class RealTexts(unittest.TestCase):
    def test_the_real_texts_pack(self):
        entries = ost.load(ROOT / "tools" / "assets" / "outpost_story")
        docs = {e["id"]: e for e in entries if e["kind"] == ost.K_DOC}
        self.assertIn(0, docs)
        for e in entries:
            if e["kind"] == ost.K_DOC and 1 <= e["id"] <= 24:
                self.assertEqual(e["mask"], 1 << (e["id"] - 1))
                arena, side = divmod(e["id"] - 1, 3)
                self.assertEqual(e["title"], "MISSION REPORT")
                self.assertEqual(e["lines"][0], (ost.L_HEADING, "%s / %s" % (ost.ARENAS[arena], ost.SIDES[side])))
                self.assertTrue(any(k == ost.L_HEADING and t.startswith("DIARY OF ") for k, t in e["lines"]))
            if e["kind"] == ost.K_DOC and e["id"] == ost.DOC_ENDING:
                self.assertEqual(e["mask"], 7 << 21)
        # whatever exists is complete: all 24 reports with a debrief each and the 8 briefings, or none yet
        reports = [i for i in docs if 1 <= i <= 24]
        self.assertIn(len(reports), (0, 24))

    def test_the_opening_is_the_c_table(self):
        src = read("src/outpost_intro_text.c")
        a = src.index("const oi_line_t outpost_intro_lines[] = {")
        b = src.index("};", a)
        c_lines = []
        for line in src[a:b].splitlines()[1:]:
            line = line.strip().rstrip(",")
            if line == "B":
                c_lines.append((ost.L_BLANK, ""))
            else:
                m = re.match(r'([HN])\("(.*)"\)$', line)
                c_lines.append((ost.L_HEADING if m.group(1) == "H" else ost.L_TEXT, m.group(2).replace('\\"', '"')))
        entries = ost.load(ROOT / "tools" / "assets" / "outpost_story")
        opening = next(e for e in entries if e["kind"] == ost.K_DOC and e["id"] == 0)
        self.assertEqual(opening["lines"], c_lines)

    def test_public_text(self):
        for path in sorted((ROOT / "tools/assets/outpost_story").glob("*.txt")):
            text = path.read_text(encoding="utf-8")
            for bad in ("Mark V", "Mark VI", "MJOLNIR", "Halo 2", "Cortana", "Itagaki", "jiggle", "Ivanoff", "Forward Unto Dawn", "Infinity", "Ghanem", "Parangosky", "Ackerson"):
                self.assertNotIn(bad, text, (path.name, bad))
            self.assertNotIn("Halsey", text, path.name)   # no named claim about anyone held: the opening says "the woman who built the first Spartans"
        h = read("src/outpost_story.h")
        for bad in ("kos.h", "<dc/", "malloc", "fopen("):
            self.assertNotIn(bad, h)
        self.assertIn("Halo: DCE DEPARTURE, not OpenCE", h)


@unittest.skipUnless(CC and PACK.exists(), "needs a compiler and assets_build/menu/fonts.pak")
class Host(unittest.TestCase):
    def test_loader(self):
        with tempfile.TemporaryDirectory() as t:
            fx = Path(t) / "fx"
            fx.mkdir()
            (fx / "fixture.txt").write_text(FIXTURE, encoding="utf-8")
            (Path(t) / "fixture.bin").write_bytes(ost.pack(ost.load(fx)))
            (Path(t) / "story.bin").write_bytes(ost.pack(ost.load(ROOT / "tools" / "assets" / "outpost_story")))
            exe = Path(t) / "t.exe"
            subprocess.run([CC, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/sh4zam/include"),
                            str(ROOT / "tests/outpost_story_test.c"), str(ROOT / "src/outpost_intro_text.c"), str(ROOT / "src/menu_widgets.c"), str(ROOT / "src/font.c"), str(ROOT / "src/controls.c"),
                            "-o", str(exe), "-lm"], check=True)
            out = subprocess.run([str(exe), str(PACK), str(Path(t) / "fixture.bin"), str(Path(t) / "story.bin")], capture_output=True, text=True)
        self.assertEqual(out.returncode, 0, out.stdout)
        self.assertIn("outpost_story_test: ok", out.stdout)


class Glue(unittest.TestCase):
    def test_every_name_in_the_glue_spec_exists(self):
        doc = read("docs/plans/OUTPOST_GLUE.md")
        src = "\n".join(p.read_text(encoding="utf-8", errors="replace") for p in sorted((ROOT / "src").glob("*.[ch]")))
        names = set(re.findall(r"\b((?:oct|ost|oaf|opx|ocx|opr)_[a-z_]+|outpost_(?:file_load|reader_play_doc|reader_reward|doc_unlocked)|level_outpost_reader_doc|ffc_(?:subst|player_text|set_player))\b", doc))
        self.assertGreater(len(names), 25)
        for n in sorted(names):
            self.assertIsNotNone(re.search(r"\b" + re.escape(n) + r"\b", src), n)
        for need in ("OUTPOST_REPO_FILES", "OCT_TALK_PANEL_W", "ost_opened_by"):
            self.assertIn(need, doc.replace("`", "") + read("tools/assets/build_map.py"))
        self.assertNotIn("Itagaki", doc)

    def test_the_host_folders_match_the_stager(self):
        import build_map
        c = read("src/outpost_files.c")
        self.assertIn('"%s"' % build_map.FIREFIGHT_FLOOD_FOLDER, c)
        self.assertIn('"%s"' % build_map.FIREFIGHT_HOST_FOLDER, c)
        for m in ("c40", "d40", "b30"):
            self.assertIn('"%s"' % m, c)
        self.assertIn("/cd/%s/%s", c)


class Staging(unittest.TestCase):
    def test_the_host_files(self):
        import build_map
        for name in ("outpost_lines.bin", "outpost_story.bin"):
            self.assertIn(name, build_map.FIREFIGHT_HOST_FILES)
        self.assertEqual(ost.BIN_NAME, "outpost_story.bin")
        import outpost_lines
        self.assertEqual(outpost_lines.BIN_NAME, "outpost_lines.bin")
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "src"
            src.mkdir()
            (src / "models.pak").write_bytes(b"x")
            disc = Path(tmp) / "disc"
            self.assertGreater(build_map.stage_firefight_host(disc, src), 0)
            host = disc / build_map.FIREFIGHT_HOST_FOLDER
            self.assertEqual((host / "outpost_story.bin").read_bytes(), ost.story_bytes())
            self.assertEqual((host / "outpost_lines.bin").read_bytes(), outpost_lines.lines_bytes())
            (src / "outpost_story.bin").write_bytes(b"mine")   # a file beside the host's own files wins
            build_map.stage_firefight_host(disc, src)
            self.assertEqual((host / "outpost_story.bin").read_bytes(), b"mine")

    def test_stage_map_hosts(self):
        src = read("tools/assets/build_map.py")
        self.assertIn("OUTPOST_REPO_FILES", src)
        self.assertIn("for f, make in OUTPOST_REPO_FILES.items():", src)


if __name__ == "__main__":
    unittest.main()
