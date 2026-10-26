"""Her rule 2026-10-25: "No bump on Chief 2 or any texture above 256 for him." The Halo 2 Chief the game loads (campaign ALT BODY row, OUTPOST / FIREFIGHT bodies on his
mesh) has no map above 256 px and no bump / detail / normal layer. The gallery's own row (h2_chief.alt_item viewer=True, build_gallery.h2_items) keeps its higher maps.
The source pins always run; the map-size check runs when the Halo 2 map and a built a10 are present (like test_h2_chief_hands)."""
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8")


class Chief2Tex256(unittest.TestCase):
    def test_play_row_source(self):
        s = read("tools/assets/h2_chief.py")
        body = s[s.index("def alt_item("):]
        body = body[:body.index("\ndef hidden_item(")]
        self.assertIn("viewer: bool = False", body)
        self.assertIn("if viewer:\n        maps[ID_DIFFUSE | 0x100]", body)   # the 512 twin and the detail map only in the viewer's row
        self.assertIn("detail = None if not viewer else", body)
        self.assertIn("if viewer else {},", body)
        self.assertNotIn("ID_BUMP", body)
        self.assertEqual(read("tools/assets/h2_chief.py").count("ALT_SIDE = 256"), 1)

    def test_mark_vi_source(self):
        s = read("tools/assets/outpost_mark_vi_f.py")
        self.assertIn("detail = None", s)
        self.assertNotIn("ID_DETAIL", s)
        self.assertNotIn("ID_BUMP", s)

    def test_viewer_row_keeps_its_maps(self):
        s = read("tools/assets/build_gallery.py")
        self.assertIn("h2_chief.alt_item(h2_chief.open_maps(), h2_chief.load_poses(), cyborg=h2_chief.cyborg_blob(assets), viewer=True)", s)

    def test_maps_at_most_256(self):
        import h2_chief as hc
        import outpost_mark_vi_f as mk6
        try:
            mp = hc.open_maps()
            poses = hc.load_poses()
            cyborg = hc.cyborg_blob()
        except BaseException as err:   # no Halo 2 map (open_maps may SystemExit) or built a10
            self.skipTest(str(err))
        _e, _m, _i, _b, stats, maps, _u = hc.alt_item(mp, poses, cyborg=cyborg)
        self.assertEqual(stats["hero512_of"], {})
        for k, e in maps.items():
            self.assertLessEqual(max(e[1], e[2]), 256, hex(k))   # (id, ow, oh, side, ...)
            self.assertLessEqual(e[3], 256, hex(k))
        for _k, e in stats["copies"].items():
            self.assertLessEqual(e[3], 256)
        self.assertNotIn(hc.ID_DETAIL, maps)
        self.assertNotIn(hc.ID_BUMP, maps)


if __name__ == "__main__":
    unittest.main()
