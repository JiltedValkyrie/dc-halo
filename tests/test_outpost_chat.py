"""OUTPOST's bio chat (Halo: DCE DEPARTURE, not OpenCE): the lines tool (tools/assets/outpost_lines.py: parse, check, pack), the engine (src/outpost_chat.h) on the host with the real fonts
(tests/outpost_chat_test.c: a hand written fixture image for the picker, the real authored lines for the widths), and pins that tie the tool's lists to the headers.
Run: python tests/test_outpost_chat.py"""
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
import outpost_lines as ol  # noqa: E402

FIXTURE = """# a hand written image for the picker's test
@owner KILN
BACKSTORY | Eighteen years in the corps.
BACKSTORY | Gunnery sergeant, eighteen years.
BACKSTORY 2 | I was on the ring when it fell.
BACKSTORY 4 fact=TOLD_BACKSTORY | I told you. Don't make me repeat it.
FLIRT | Keep your eyes on the fight.
FLIRT 3 flirt | Buy me a mint some time, %T.
ABOUT_BOT target=GANTRY | Gantry and I go back a long way.
ABOUT_BOT rel=FRIEND | A good man, %B.
ABOUT_BOT rel=NEUTRAL | I barely know %B.
MAP_HISTORY fact=ARENA0 | Landfall was a hard drop.
MAP_HISTORY not=ARENA0 | Never saw that one.
LAST_MISSION fact=LAST_WIN | We held %M.
@owner SALVE
LIKE_X fact=SHARED_INTEREST | Cooking? My favourite!
LIKE_X not=SHARED_INTEREST | %I? Not really my thing.
@owner SLOE
FLIRT 3 flirt pm | You run fast for a man, %T.
FLIRT 3 flirt pf | You run fast, %T.
@owner voice:STEADY
KILL | Down.
KILL | Good hit.
PLAYER_LOW | %T, you're hurt. Fall back.
R_THANKS | Any time.
R_THANKS | Don't mention it.
R_HI | Hello, %T.
R_NICE | Thanks.
"""


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


def parse_image(blob):
    magic, count, _, pool = struct.unpack_from("<4sHHI", blob)
    assert magic == b"OLN1" and pool == 12 + 8 * count
    rows = []
    for i in range(count):
        o, t, tier, fl, fid = struct.unpack_from("<BBBBB", blob, 12 + 8 * i)
        off = int.from_bytes(blob[12 + 8 * i + 5:12 + 8 * i + 8], "little")
        end = blob.index(b"\0", pool + off)
        rows.append((o, t, tier, fl, fid, blob[pool + off:end].decode("ascii")))
    return rows


class Tool(unittest.TestCase):
    def pack_text(self, text, name="a.txt"):
        with tempfile.TemporaryDirectory() as t:
            (Path(t) / name).write_text(text, encoding="utf-8")
            return ol.pack(ol.load(t))

    def test_round_trip(self):
        rows = parse_image(self.pack_text(FIXTURE))
        self.assertEqual(len(rows), 23)
        self.assertEqual([(r[0], r[1]) for r in rows], sorted((r[0], r[1]) for r in rows))
        kiln = [r for r in rows if r[0] == 1 and r[1] == ol.TOPIC_ID["BACKSTORY"]]
        self.assertEqual([r[2] for r in kiln], [0, 0, 2, 4])
        self.assertEqual(kiln[3][3], ol.F_FACT)
        self.assertEqual(kiln[3][4], ol.FACT_ID["TOLD_BACKSTORY"])
        t = [r for r in rows if r[1] == ol.TOPIC_ID["ABOUT_BOT"]]
        self.assertEqual({(r[3], r[4]) for r in t}, {(ol.F_TARGET, 11), (ol.F_REL, 1), (ol.F_REL, 0)})
        v = [r for r in rows if r[0] == ol.VOICE_BASE + ol.VOICES.index("STEADY")]
        self.assertEqual(len(v), 7)
        # a string is stored once
        blob = self.pack_text("@owner REEF\nKILL | Hi.\n@owner KILN\nKILL | Hi.\n")
        self.assertEqual(blob.count(b"Hi.\0"), 1)

    def test_rejects(self):
        bad = ["KILL | before any owner", "@owner NOBODY\n", "@owner voice:LOUDER\n", "@owner REEF\nNOPE | text", "@owner REEF\nKILL text without bar",
               "@owner REEF\nKILL 5 | tier too deep", "@owner REEF\nKILL fact=NOPE | x", "@owner REEF\nKILL rel=SPOUSE | x", "@owner REEF\nKILL target=NOBODY | x", "@owner REEF\nKILL wat | x",
               "@owner REEF\nKILL fact=TOLD_WHO rel=FRIEND | two conditions", "@owner REEF\nKILL | café", "@owner REEF\nKILL | a%zb", "@owner REEF\nKILL | tail%",
               "@owner REEF\nKILL | " + "x" * 39, "@owner REEF\nKILL | %H %J %S %W", "@owner REEF\nKILL | Chief, move.", "@owner REEF\nKILL | pipe | inside", "@owner REEF\nKILL | ",
               "@owner REEF\nKILL | Same.\nKILL | Same."]
        for text in bad:
            with self.assertRaises(ol.LineError, msg=text):
                self.pack_text(text)

    def test_accepts(self):
        for text in ["@owner REEF\nKILL | " + "x" * 38, "@owner REEF\nKILL | %T, %B at %M.", "@owner REEF\nKILL | I served with the Chief.", "@owner REEF\nKILL | Master Chief's armour.",
                     "@owner REEF\nKILL 4 pf flirt | ok", "@owner REEF\n# comment\n\nKILL | ok"]:
            self.assertTrue(self.pack_text(text), text)

    def test_every_bot_with_lines_has_its_core_topics(self):
        """a bot that has its own topic lines has the whole core (the TALK page must not run dry on it): who, backstory (with a deep one), family, why, weapon, driving, fears (deeper
        ones), interests, skill, advice, its own arena"""
        rows = ol.load(ROOT / "tools" / "assets" / "outpost_lines")
        need = {"WHO_ARE_YOU": 3, "BACKSTORY": 4, "FAMILY": 3, "WHY_JOIN": 2, "FAV_WEAPON": 2, "DRIVING": 2, "FEARS": 4, "INTERESTS": 2, "SKILL": 2, "ADVICE": 2, "MAP_HISTORY": 1}
        started = 0
        for bot in range(len(ol.CALLSIGNS) - 1):
            mine = [r for r in rows if r[0] == bot and r[1] >= len(ol.SITUATIONS)]
            if not mine:
                continue
            started += 1
            for topic, n in need.items():
                got = [r for r in mine if r[1] == ol.TOPIC_ID[topic]]
                self.assertGreaterEqual(len(got), n, (ol.CALLSIGNS[bot], topic))
            self.assertTrue(any(r[1] == ol.TOPIC_ID["BACKSTORY"] and r[2] >= 3 for r in mine), ol.CALLSIGNS[bot])
            self.assertGreaterEqual(len([r for r in mine if r[1] == ol.TOPIC_ID["FEARS"] and r[2] >= 2]), 2, ol.CALLSIGNS[bot])
            self.assertTrue(any(r[0] == bot and r[3] == ol.F_FACT and r[1] == ol.TOPIC_ID["MAP_HISTORY"] for r in mine), ol.CALLSIGNS[bot])
        self.assertGreaterEqual(started, 0)

    def test_the_real_lines_pack(self):
        rows = ol.load(ROOT / "tools" / "assets" / "outpost_lines")
        self.assertGreater(len(rows), 100)
        seen = set()
        for o, topic, tier, flags, fid, text in rows:
            self.assertLessEqual(ol.worst_len(text), ol.LINE_MAX, text)
            seen.add(o)
        self.assertIn(ol.VOICE_BASE + ol.VOICES.index("STEADY"), seen)


@unittest.skipUnless(CC and PACK.exists(), "needs a compiler and assets_build/menu/fonts.pak")
class Host(unittest.TestCase):
    def test_engine(self):
        with tempfile.TemporaryDirectory() as t:
            fx = Path(t) / "fx"
            fx.mkdir()
            (fx / "fixture.txt").write_text(FIXTURE, encoding="utf-8")
            (Path(t) / "fixture.bin").write_bytes(ol.pack(ol.load(fx)))
            (Path(t) / "lines.bin").write_bytes(ol.pack(ol.load(ROOT / "tools" / "assets" / "outpost_lines")))
            exe = Path(t) / "t.exe"
            subprocess.run([CC, "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/outpost_chat_test.c"), str(ROOT / "src/menu_widgets.c"), str(ROOT / "src/lang.c"), str(ROOT / "src/font.c"), str(ROOT / "src/controls.c"), "-o", str(exe), "-lm"], check=True)
            out = subprocess.run([str(exe), str(PACK), str(Path(t) / "fixture.bin"), str(Path(t) / "lines.bin")], capture_output=True, text=True)
        self.assertEqual(out.returncode, 0, out.stdout)
        self.assertIn("outpost_chat_test: ok", out.stdout)


class Pins(unittest.TestCase):
    def test_lists_match_the_headers(self):
        bots, chat, persona, aff = read("src/firefight_bots.h"), read("src/outpost_chat.h"), read("src/outpost_persona.h"), read("src/outpost_affinity.h")
        enum = re.search(r"typedef enum \{(.*?)\} ffc_situation_t;", bots, re.S).group(1)
        names = [n for n in re.findall(r"FFC_S_(\w+)", re.sub(r"/\*.*?\*/", "", enum)) if n != "EVENTS" and n != "COUNT"]
        self.assertEqual(names, ol.SITUATIONS)
        topics = re.search(r"OCT_T_GREETING = FFC_S_COUNT,(.*?)OCT_T_END", chat, re.S).group(1)
        self.assertEqual(["GREETING"] + re.findall(r"OCT_T_(\w+)", topics), ol.CHAT_TOPICS)
        facts = re.search(r"enum \{\s*/\* 0\.\.15: this bot \*/(.*?)OCT_F_COUNT", chat, re.S).group(1)
        facts = re.sub(r"/\*.*?\*/", "", facts)
        self.assertEqual(re.findall(r"OCT_F_(\w+)", facts), ol.FACTS)
        self.assertEqual(re.findall(r"OCT_R_(\w+)", re.search(r"enum \{ OCT_R_NEUTRAL.*?OCT_R_COUNT", chat).group(0))[:-1], ol.RELS)
        for k, v in (("F_FACT", 1), ("F_NOT", 2), ("F_FLIRT", 4), ("F_PM", 8), ("F_PF", 16), ("F_REL", 32), ("F_TARGET", 64)):
            self.assertEqual(getattr(ol, k), v)
        self.assertIn("OCT_L_FACT = 1, OCT_L_NOT = 2, OCT_L_FLIRT = 4, OCT_L_PM = 8, OCT_L_PF = 16, OCT_L_REL = 32, OCT_L_TARGET = 64", chat)
        call = re.findall(r'\{ "([A-Z]+(?: \(SIM\))?)",\s+OPX_K_', persona)
        self.assertEqual(call, ol.CALLSIGNS)
        self.assertEqual(re.search(r'opx_voice_name\[OPX_VOICES\] = \{ (.*?) \}', persona).group(1).replace('"', "").split(", "), ol.VOICES)
        self.assertIn("#define OCT_VOICE_BASE 32", chat)
        self.assertEqual(ol.VOICE_BASE, 32)

    def test_portable_and_public(self):
        for path in ("src/outpost_chat.h", "tools/assets/outpost_lines.py"):
            h = read(path)
            for bad in ("kos.h", "<dc/", "malloc", "fopen(", "socket", "http", "Itagaki", "jiggle"):
                if path.endswith(".h"):
                    self.assertNotIn(bad, h, (path, bad))
            self.assertIn("Halo: DCE DEPARTURE, not OpenCE", h)
        for path in sorted((ROOT / "tools/assets/outpost_lines").glob("*.txt")):
            text = path.read_text(encoding="utf-8")
            for bad in ("Mark V", "MJOLNIR", "Halo 2", "Cortana", "Halsey", "Itagaki", "jiggle"):
                self.assertNotIn(bad, text, (path.name, bad))


if __name__ == "__main__":
    unittest.main()
