"""The menu text pass (user 2026-10-24, via the lead): the VIDEO notes say only what an option DOES, in numbers a player can match.
No RAM / VRAM / video memory / texture memory, no explanation of what the CPU or the GPU does: the card (src/video_costs.c) carries the cost information.
Since 2026-11-10 (her ruling, F-NOTES-NEUTRAL) a note elsewhere may name its cost in plain words, never a judgement ("Uses more CPU.", "Loads take more time.": the
debug rows, EXPERIENCE, and the OBJECT LIGHTING MAX note): PLAIN_COST is that one allowed sentence; every other cost or memory word stays out.
The removed wording and the engineering facts are in docs/PERF_NOTES.md "Video menu text pass". The GAME_GUIDE row carries 'SH4DER-PVR Copyright (c) 2026 Jilted Valkyrie'; since 2026-11-03 (Lead ruling A) the credits hold it, not the menu notes.
Run: python tests/test_menu_text_pass.py"""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FORBIDDEN = re.compile(r"(?i)\bvram\b|video memory|texture memory|\bram\b|\bmemory\b|\bcpu\b|\bgpu\b|graphics chip|\bcosts?\b|\bcheap(?:er|est)\b|\bexpensive\b")
CREDIT = "SH4DER-PVR Copyright (c) 2026 Jilted Valkyrie"   # her order 2026-11-27: SH4DOW-DC is part of SH4DER-PVR, no credit of its own anywhere
PLAIN_COST = re.compile(r"Uses (?:more|the least|the most) CPU\.")   # F-NOTES-NEUTRAL (her ruling 2026-11-10): a note may name its cost, in these words only


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


def strip_comments(text):
    return re.sub(r"/\*.*?\*/", "", text, flags=re.S)


class MenuText(unittest.TestCase):
    def test_the_video_notes_say_what_the_option_does(self):
        draw = read("src/menu_draw.c")
        region = draw[draw.index("static const char *const levels[]"):draw.index("/* ---- pages */")]
        found = FORBIDDEN.findall(PLAIN_COST.sub("", strip_comments(region)))
        self.assertEqual(found, [], "cost or memory wording in video_row_text")
        # the note of the wide-test page too
        wide = draw[draw.index("May blank the screen."):][:120]
        self.assertFalse(FORBIDDEN.search(wide), wide)

    def test_no_wu_and_no_geometry_counts_in_player_text(self):
        """Her ruling 2026-10-25: distances are metres (Halo's world unit is 3.048 m), and no triangle / vertex counts in any description: menu strings.
        Engineering docs, comments, debug logs and the DEBUG INFO tiers' own lists keep them."""
        words = re.compile(r"(?i)(wu|tris?|triangles?|verts?|vertex|vertices|polys?|polygons?)")
        draw = strip_comments(read("src/menu_draw.c"))
        literals = re.findall(r'"((?:[^"\
]|\.)*)"', draw)
        self.assertEqual([t for t in literals if words.search(t)], [], "wu or a geometry count in a menu string")
        self.assertIn("static int metres(float wu)", read("src/menu_draw.c"))

    def test_foggy_hill_credit(self):
        draw = read("src/menu_draw.c")
        self.assertEqual(draw.count(CREDIT), 0)   # the notes (MENU_WORDING.md G3, 2026-11-03) carry no credit: SH4DOW-DC's copyright is in the credits (Lead ruling A)
        credits = read("src/credits_text.c")
        # #74 / her order 2026-11-27: SH4DOW-DC is part of SH4DER-PVR, no roll line of its own; the one SH4DER-PVR credit carries the holder and the collaborator
        self.assertIn('N("SH4DER-PVR"), N("(Energy Sword/Hologram Glow)"), N("Copyright (c) 2026 Jilted Valkyrie"), N("Collaborator: cypressru"),', credits)
        self.assertNotIn("SH4DOW_HOLDER", credits)
        self.assertNotIn("SH4DOW-DC (Rockfort", credits)


if __name__ == "__main__":
    unittest.main()
