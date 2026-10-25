"""OUTPOST menu music (src/outpost_music.h, src/audio.c audio_music_select, src/musicstream.c music_track_pick): only tracks the disc already carries, a missing track falls back
to the title theme, nothing composed or imported. music_track_pick is host tested in tests/musicstream_test.c (tests/test_musicstream.py runs it); this file pins the table against the track list.
Run: python -m unittest tests.test_outpost_music"""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def source(rel):
    return (ROOT / rel).read_text(encoding="utf-8").replace("\r\n", "\n")


class Table(unittest.TestCase):
    header = source("src/outpost_music.h")
    audio_c = source("src/audio.c")
    audio_h = source("src/audio.h")

    def tracks(self):
        block = self.audio_c[self.audio_c.index("static const struct { const char *name, *path; } tracks[TRACKS] = {"):]
        block = block[:block.index("};")]
        return re.findall(r'\{ "([A-Z0-9 :]+)", "(/cd/[a-z0-9_.]+)" \}', block)

    def test_track_indices_are_the_track_list(self):
        names = [t[0] for t in self.tracks()]
        enum = re.search(r"enum \{ OM_TRACK_TITLE = 0, OM_TRACK_NIGHT = 1, OM_TRACK_OPENING = 2, OM_TRACK_LONG = 3, OM_TRACK_ENDING = 4 \};", self.header)
        self.assertTrue(enum)
        self.assertEqual(names[:5], ["TITLE THEME", "UNDER COVER OF NIGHT", "PILLAR OF AUTUMN OPENING", "THE MAW: LONG ENCOUNTER", "ENDING"])
        for i, name in enumerate(("TITLE", "NIGHT", "OPENING", "LONG", "ENDING")):
            self.assertIn(f"#define AUDIO_TRACK_{name} {i}\n", self.audio_h)

    def test_only_existing_tracks_and_no_new_file(self):
        paths = [t[1] for t in self.tracks()]
        self.assertEqual(paths[0], "/cd/music.dat")
        rows = re.findall(r"\[(OM_[A-Z_]+)\]\s*= (OM_TRACK_[A-Z]+)", self.header)
        self.assertEqual(len(rows), 13)
        self.assertEqual({r[1] for r in rows} - {"OM_TRACK_TITLE", "OM_TRACK_NIGHT", "OM_TRACK_OPENING", "OM_TRACK_LONG", "OM_TRACK_ENDING"}, set())
        for forbidden in ("fopen", ".dcm", ".dat", "snd_", "malloc"):
            self.assertNotIn(forbidden, self.header.replace("(PILLAR OF AUTUMN OPENING)", ""))   # a table only: nothing is read, composed or imported here
        # every page of the enum has a row
        pages = re.search(r"enum \{ (OM_NONE.*?), OM_PAGES \};", self.header).group(1).replace("\n", " ").split(",")
        self.assertEqual([p.strip() for p in pages], [r[0] for r in rows])

    def test_outside_outpost_is_the_title_theme(self):
        self.assertIn("[OM_NONE]     = OM_TRACK_TITLE", self.header)
        self.assertIn("return page > 0 && page < OM_PAGES ? outpost_music_table[page] : OM_TRACK_TITLE;", self.header)

    def test_the_mission_pages_keep_the_title_theme(self):
        for page in ("OM_MISSIONS", "OM_CONTRACT", "OM_DEBRIEF", "OM_HUB", "OM_BASE"):
            self.assertRegex(self.header, rf"\[{page}\]\s*= OM_TRACK_TITLE")

    def test_select_goes_through_the_pick_and_the_same_stream(self):
        self.assertIn("const int pick = music_track_pick(usable, TRACKS, track);", self.audio_c)
        self.assertIn("return pick == track_now ? track_now : switch_track(pick);", self.audio_c)
        self.assertIn("if (stream == SND_STREAM_INVALID || !have_music || player_paused) return -1;", self.audio_c)
        self.assertIn("static int switch_track(int next) {", self.audio_c)
        self.assertEqual(self.audio_c.count("switch_track("), 3)   # the definition, the cycle and the select
        self.assertIn("int audio_music_select(int track);", self.audio_h)
        self.assertIn("int music_track_pick(const uint8_t *usable, int count, int wanted);", source("src/musicstream.h"))

    def test_table_compiles_and_answers(self):
        compiler = shutil.which(os.environ.get("CC", "gcc"))
        if not compiler:
            self.skipTest("host compiler unavailable")
        prog = '#include <stdio.h>\n#include "outpost_music.h"\nint main(void){for(int p=-1;p<=OM_PAGES;p++)printf("%d ",outpost_music_track(p));return 0;}\n'
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            (tmp / "t.c").write_text(prog)
            subprocess.run([compiler, "-std=gnu17", "-Wall", "-Wextra", "-Werror", "-I" + str(ROOT / "src"), str(tmp / "t.c"), "-o", str(tmp / "t.exe")], check=True)
            out = subprocess.run([str(tmp / "t.exe")], capture_output=True, text=True).stdout.split()
        got = [int(x) for x in out]
        self.assertEqual(got[0], 0)    # page -1: outside OUTPOST
        self.assertEqual(got[1], 0)    # OM_NONE
        self.assertEqual(got[-1], 0)   # past the table
        self.assertEqual(got[2:2 + 13 - 1], [0, 0, 0, 0, 1, 1, 1, 1, 1, 0, 2, 4])


if __name__ == "__main__":
    unittest.main()
