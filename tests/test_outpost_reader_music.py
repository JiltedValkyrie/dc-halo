"""OUTPOST story reader music (src/outpost_reader_music.h, outpost_intro_play.c; Halo: DCE DEPARTURE): one song per document, her ruling 2026-10-27 (the Halo 2 theme by default,
A ROOM WITH A DOOR or a fitting Halo song where a page is more somber, her opening and end themes where they belong). Pins the table against the document list and the mood
classification, and the fallback wiring. The stream and the ear are booted by hand. Run: python tests/test_outpost_reader_music.py"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


# the mood classification (doc -> song), 2026-10-27: 0 the opening theme, 29 the end theme, the somber pages ROOM / NIGHT / LONG / ENDING, every other page the Halo 2 theme
MAPPING = {0: "ROOM", 3: "ROOM", 4: "ROOM", 5: "ROOM", 8: "NIGHT", 24: "ROOM", 26: "LONG", 27: "ENDING", 29: "WATCH", 30: "NIGHT"}


class Table(unittest.TestCase):
    header = read("src/outpost_reader_music.h")

    def rows(self):
        block = self.header[self.header.index("static const uint8_t orm_table[ORM_DOCS] = {"):]
        block = block[:block.index("};")]
        return re.findall(r"ORM_([A-Z0-9]+),\s*/\*\s*(\d+) ", block)

    def test_one_row_per_document(self):
        self.assertIn("#define OD_DOCS 31", read("src/outpost_docs.h"))
        self.assertIn("#define ORM_DOCS 31", self.header)
        rows = self.rows()
        self.assertEqual([int(n) for _, n in rows], list(range(31)))
        self.assertEqual({int(n): s for s, n in rows}, {d: MAPPING.get(d, "H2THEME") for d in range(31)})

    def test_the_files(self):
        paths = re.findall(r'"(/cd/[a-z0-9_.]+)"', self.header)
        self.assertEqual(paths, ["/cd/gallery_h2theme.dcm", "/cd/dce_outpost_opening.dcm", "/cd/gallery_night.dcm", "/cd/gallery_long.dcm", "/cd/gallery_ending.dcm",
                                 "/cd/dce_outpost_endtheme.dcm"])
        self.assertIn(paths[0], read("src/outpost_intro.h"))                    # the default is OI_MUSIC_PATH
        disc = read("src/discography.h")
        for p in paths[1:]:
            self.assertIn(f'"{p}"', disc)                                        # every song is a DISCOGRAPHY file: no copy of its own
        import stage_discs
        for name in ("dce_outpost_opening.dcm", "dce_outpost_endtheme.dcm"):
            self.assertTrue(stage_discs.root_on_disc(name, 1) and stage_discs.root_on_disc(name, 2), name)   # her opening and end themes: on the disc the player is on

    def test_compiles_and_answers(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host compiler unavailable")
        prog = ('#include <stdio.h>\n#include "outpost_reader_music.h"\n'
                'int main(void){for(unsigned d=0;d<=ORM_DOCS;d++)printf("%d %d %s\\n",orm_song(d),orm_once(orm_song(d)),orm_path(orm_song(d)));'
                'printf("%s %s\\n",orm_path(-1),orm_path(ORM_SONGS));return 0;}\n')
        with tempfile.TemporaryDirectory() as t:
            (Path(t) / "t.c").write_text(prog)
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(Path(t) / "t.c"), "-o", str(Path(t) / "t.exe")], check=True)
            lines = subprocess.run([str(Path(t) / "t.exe")], capture_output=True, text=True, check=True).stdout.split("\n")
        self.assertEqual(lines[0], "1 0 /cd/dce_outpost_opening.dcm")   # the opening: A ROOM WITH A DOOR, looped
        self.assertEqual(lines[29], "5 1 /cd/dce_outpost_endtheme.dcm")  # THE LONG WATCH: once
        self.assertEqual(lines[1], "0 0 /cd/gallery_h2theme.dcm")
        self.assertEqual(lines[31], "0 0 /cd/gallery_h2theme.dcm")       # past the table (~0u: no document selected): the default
        self.assertEqual(lines[32], "/cd/gallery_h2theme.dcm /cd/gallery_h2theme.dcm")


class Wiring(unittest.TestCase):
    def test_the_reader_and_the_opening(self):
        play = read("src/outpost_intro_play.c")
        self.assertIn('#include "outpost_reader_music.h"', play)
        reader = play[play.index("int outpost_reader_play_doc("):]
        self.assertIn("const unsigned doc = osa_take_doc();", reader)
        self.assertIn("osa_page_open(doc, d, r.y);", reader)
        self.assertIn("audio_player_open(orm_path(song), orm_once(song), 0) == 0", reader)
        self.assertIn("song != ORM_H2THEME && audio_player_open(OI_MUSIC_PATH, OI_READER_MUSIC_ONCE, 0) == 0", reader)   # a song not on this disc: the theme
        opening = play[play.index("int outpost_intro_play("):play.index("int outpost_reader_play(")]
        self.assertIn("audio_player_open(orm_path(orm_song(0)), OI_INTRO_ROOM_ONCE, 0) == 0 || audio_player_open(OI_MUSIC_PATH, OI_INTRO_MUSIC_ONCE, 0) == 0", opening)
        self.assertIn("#define OI_INTRO_ROOM_ONCE 0", read("src/outpost_intro.h"))   # 198 s of song under the 343 s scene: looped, the scene fades it out
        self.assertNotIn("osa_take_doc()", play.replace("const unsigned doc = osa_take_doc();", ""))   # taken once


if __name__ == "__main__":
    unittest.main()
