"""A match and FIREFIGHT always get the foot cones (her standing rule 2026-11-30, docs/EXECUTIVEACTIONS.md): level.c video_live forces VIDEO_SHADOW_FAIRY, menu.c menu_fx_row_forced
dims OBJECT SHADOWS there (the saved value stays shown), the note is in every language file. Source pins."""
import json
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
NOTE = "Always foot cones in MULTIPLAYER and FIREFIGHT."


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8")


class MpFootCones(unittest.TestCase):
    def test_video_live_forces_the_cones(self):
        c = read("src/level.c")
        i = c.index("static const video_t *video_live(video_t *dst, const video_t *src) {")
        body = c[i:c.index("\n}\n", i)]
        self.assertIn("(DCE_MULTIPLAYER || firefight_mode)", body)
        self.assertIn("dst->object_shadows = VIDEO_SHADOW_FAIRY;", body)
        self.assertNotIn("video_shadow_kept", body)   # the saved video_t is never written: dst is a copy

    def test_the_row_is_dim_in_a_match(self):
        m = read("src/menu.c")
        i = m.index("int menu_fx_row_forced(int row) {")
        body = m[i:m.index("\n}\n", i)]
        self.assertIn("VROW_OBJECT_SHADOWS", body)

    def test_the_note_is_drawn_and_translated(self):
        d = read("src/menu_draw.c")
        self.assertIn('#define MENU_FOOT_CONES_NOTE "%s"' % NOTE, d)
        self.assertGreaterEqual(len(re.findall(r"MENU_FOOT_CONES_NOTE", d)), 3)   # the define, the VIDEO page, the MULTIPLAYER DREAMCAST page
        for lang in ("en", "de", "el", "fr", "it", "ja", "pt", "ru"):
            strings = json.loads(read("src/lang_%s.json" % lang))["strings"]
            row = [s for s in strings if s["text"] == NOTE]
            self.assertEqual(len(row), 1, lang)
            if lang != "en":
                self.assertTrue(row[0]["tr"] and row[0]["tr"] != NOTE, lang)


if __name__ == "__main__":
    unittest.main()
