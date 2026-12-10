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
@doc 6 SIMULATION REPORT
@unlock 5
H DEBRIEF
N Held.
@doc 28 THE CONTRACTS
@unlock
H HOW
N It began.
@doc 29 THE ENDING
@unlock 26
N It is done.
@brief 1
L OUTPOST CALLING.
L TEN WAVES.
@debrief 1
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
        self.assertEqual((magic, entries, lines), (b"OST2", 6, 12))
        self.assertEqual(pool, 12 + 16 * 6 + 4 * 12)
        kinds = [(blob[12 + 16 * i], blob[13 + 16 * i]) for i in range(6)]
        self.assertEqual(kinds, sorted(kinds))

    def test_rejects(self):
        bad = ["N before any doc", "@doc 99 TITLE\nN x", "@doc 1 " + "T" * 25 + "\nN x", "@doc 1 T\nN " + "x" * 35, "@doc 1 T\nX no kind", "@doc 1 T\nN caf\u00e9", "@doc 1 T\nN {WHO}",
               "@doc 1 T\n@unlock 27\nN x", "@doc 1 T\n@unlock x\nN x", "@doc 1 T\nN Chief, move.", "@doc 1 T\nN x\n@doc 1 T\nN y", "@doc 1 T", "@brief LANDFALL\nL a\nL b", "@brief 0\nL a\nL b",
               "@brief 28\nL a\nL b", "@brief 1\nL a", "@brief 1\nL a\nL b\nL c", "@brief 1\nL " + "x" * 39 + "\nL b", "@debrief 1 FLOOD\nL a\nL b", "@debrief 1\nL a", "@debrief 28\nL a\nL b", "@brief 1\nN x\nL b",
               "@unlock 3\nN x", "@brief 1\nL a\nL b\n@brief 1\nL a\nL b"]
        for text in bad:
            with self.assertRaises(ost.StoryError, msg=text):
                self.pack_text(text)

    def test_accepts(self):
        for text in ["@doc 1 T\nN the Chief walked", "@doc 1 T\nN {TAG} and {SIR}", "@doc 1 T\nN " + "x" * 34, "@doc 1 T\nN The Master Chief is missing.", "@doc 1 T\nN Roster: CHIEF (SIM).", "@doc 1 T\n@unlock\nN always", "@brief 27\nL a\nL b", "@doc 1 T\nH A\n-\nN b"]:
            self.assertTrue(self.pack_text(text), text)

    def test_ids(self):
        self.assertEqual((ost.DOC_OPENING, ost.DOC_TIE_IN, ost.DOC_ENDING, ost.DOC_BRIDGE, ost.CONTRACTS), (0, 28, 29, 30, 27))

    def test_the_repo_sources_are_complete(self):
        entries = ost.load(ost.DEFAULT_DIR)
        ost.check_complete(entries)   # contracts 1..27 each once: briefing, debrief, report with bit n - 1; documents 0, 28, 29, 30
        keys = [(e["kind"], e["id"]) for e in entries]
        self.assertEqual(len(keys), len(set(keys)))
        self.assertEqual(len([k for k in keys if k[0] == ost.K_BRIEF]), 27)
        self.assertEqual(len([k for k in keys if k[0] == ost.K_DEBRIEF]), 27)
        self.assertEqual(len([k for k in keys if k[0] == ost.K_DOC]), 31)
        incomplete = [e for e in entries if not (e["kind"] == ost.K_DOC and e["id"] == 7)]
        with self.assertRaises(ost.StoryError):
            ost.check_complete(incomplete)


class RealTexts(unittest.TestCase):
    def test_the_real_texts_pack(self):
        entries = ost.load(ROOT / "tools" / "assets" / "outpost_story")
        docs = {e["id"]: e for e in entries if e["kind"] == ost.K_DOC}
        self.assertIn(0, docs)
        for e in entries:
            if e["kind"] == ost.K_DOC and 1 <= e["id"] <= 27:
                self.assertEqual(e["mask"], 1 << (e["id"] - 1))
                self.assertIn(e["title"], ("MISSION REPORT", "SIMULATION REPORT"))
                self.assertEqual(e["title"] == "SIMULATION REPORT", e["id"] in (6, 14, 19, 25))   # the four WAR GAMES contracts
                self.assertEqual(e["lines"][0][0], ost.L_HEADING)
                self.assertTrue(any(k == ost.L_HEADING and t.startswith("DIARY OF ") for k, t in e["lines"]) or e["id"] in (6, 14, 19, 25), e["id"])
            if e["kind"] == ost.K_DOC and e["id"] == ost.DOC_ENDING:
                self.assertEqual(e["mask"], 1 << 26)
            if e["kind"] == ost.K_DOC and e["id"] == ost.DOC_BRIDGE:
                self.assertEqual(e["mask"], 1 << 13)

    def test_headings_follow_the_chain_table(self):
        """Each report's first line names its contract's place: the chain table (src/outpost_chain.h) and the story agree."""
        table = re.findall(r'\{ "([A-Z0-9 ]+)", "([A-Z0-9 ,]+)", "(\w+)", (?:"\w+"|NULL), OPC_(\w+), (\d)', read("src/outpost_chain.h"))
        self.assertEqual(len(table), 27)
        entries = ost.load(ost.DEFAULT_DIR)
        for n, (level, place, mp, side, stars) in enumerate(table, 1):
            doc = next(e for e in entries if e["kind"] == ost.K_DOC and e["id"] == n)
            heading = doc["lines"][0][1]
            if place.startswith("WAR GAMES"):
                self.assertTrue(heading.endswith(" / " + side), (n, heading))
            elif n == 23:
                self.assertEqual(heading, "FLOODED BAY / " + side)   # the page's short heading for SHUTTLE BAY, FLOODED (the column is 34 characters)
            else:
                self.assertEqual(heading, "%s / %s" % (place, side), n)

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
            subprocess.run([CC, "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/outpost_story_test.c"), str(ROOT / "src/outpost_intro_text.c"), str(ROOT / "src/menu_widgets.c"), str(ROOT / "src/lang.c"), str(ROOT / "src/font.c"), str(ROOT / "src/controls.c"),
                            "-o", str(exe), "-lm"], check=True)
            out = subprocess.run([str(exe), str(PACK), str(Path(t) / "fixture.bin"), str(Path(t) / "story.bin")], capture_output=True, text=True)
        self.assertEqual(out.returncode, 0, out.stdout)
        self.assertIn("outpost_story_test: ok", out.stdout)


class Glue(unittest.TestCase):
    def test_every_name_in_the_glue_spec_exists(self):
        if not (ROOT / "docs/archive/outpost/OUTPOST_GLUE.md").exists():
            self.skipTest("docs/archive is git-ignored")
        doc = read("docs/archive/outpost/OUTPOST_GLUE.md")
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


class PlayerAddressTests(unittest.TestCase):
    def test_no_hard_coded_gendered_address_in_story_text(self):
        """#51 F-OST-SEX-TOKENS: the player is addressed only through {SIR} (sir / ma'am by profile sex, outpost_intro.h); no story row carries a literal sir, madam or ma'am."""
        found = []
        for f in sorted((ROOT / "tools" / "assets" / "outpost_story").glob("*.txt")):
            for n, line in enumerate(f.read_text(encoding="utf-8").splitlines(), 1):
                if line.lstrip().startswith("#"):
                    continue
                if re.search(r"(sir|ma'am|madam|miss|mister)", re.sub(r"\{SIR\}", "", line), re.I):
                    found.append(f"{f.name}:{n}: {line}")
        self.assertEqual(found, [])


class ContractLedger(unittest.TestCase):
    def test_the_ledger_is_one_step_dimmer_than_the_order(self):
        """F-CONTRACT-LEDGER-DIM (Gouache 2026-11-07): the brief keeps its mixed-case 'Enemy: ... Hold ... for N waves.' line, drawn in the menu's mute colour under the order lines."""
        draw = read("src/menu_draw.c")
        self.assertIn("const char *note_dim;", draw)
        self.assertEqual(draw.count("c.note = brief; c.note_dim = ledger;"), 2)   # the CONTINUE card and the CONTRACTS card
        self.assertIn("c.note = story; c.note_dim = ledger;", draw)   # the briefing page card (its OBJECTIVE block keeps the one-run text)
        self.assertEqual(draw.count("c->note_dim, MW_MUTE"), 2)   # the panel card and the two-column card: the ledger in MW_MUTE
        self.assertIn("#define MW_MUTE     0xff808e98u", read("src/menu_widgets.h"))   # the menu's mute colour
        self.assertIn('"Enemy: %s. Hold %s for 10 waves%s."', draw)
        self.assertIn("#define PANEL_DIM_LINES 2", draw)   # the panel reserves 3 + 2 note lines when a ledger run is there (geometry measured below)
        self.assertEqual(draw.count("mw_wrap_fit2("), 2)   # panel card and two-column card: story and ledger under ONE fit, never the ledger alone at the floor

    @unittest.skipUnless(CC and PACK.exists(), "needs a compiler and fonts.pak")
    def test_the_geometry_on_the_real_briefings(self):
        """F-CONTRACT-LEDGER-DIM (Parity: the dim run overflowed): all 27 briefings + ledgers through mw_wrap_fit2 with the panel's numbers: contract 1 is 5 lines at 100 %, none draws below the room."""
        with tempfile.TemporaryDirectory() as directory:
            exe, story = Path(directory) / "ledger_fit_test.exe", Path(directory) / "outpost_story.bin"
            subprocess.run([sys.executable, str(ROOT / "tools" / "assets" / "outpost_story.py"), "-o", str(story)], check=True, capture_output=True)
            subprocess.run([CC, "-std=gnu11", "-O1", "-Wall", "-Wextra", "-Werror", "-include", str(ROOT / "tests" / "host_no_dialogs.h"), "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party" / "SH4DER-PVR" / "third_party" / "sh4zam" / "include"),
                            str(ROOT / "tests" / "ledger_fit_test.c"), str(ROOT / "src" / "menu_widgets.c"), str(ROOT / "src" / "lang.c"), str(ROOT / "src" / "font.c"), "-o", str(exe), "-lm"], check=True)
            run = subprocess.run([str(exe), str(PACK), str(story)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("contract 1: 5 lines at 100 %, last baseline 156 (room 156)", run.stdout)


if __name__ == "__main__":
    unittest.main()
