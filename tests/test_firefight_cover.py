"""FIREFIGHT cover posts (69, her second playtest item 20: "need more cover points"; Halo: DCE DEPARTURE): tests/firefight_cover_test.c on the plane and the BSP arenas, and the wiring."""
import unittest

import sys as _sys
from pathlib import Path as _Path
_sys.path.insert(0, str(_Path(__file__).resolve().parent))   # tests/ siblings import each other by module name (python -m unittest tests.X)
import test_firefight
from test_firefight import read


class Cover(unittest.TestCase):
    run_c = test_firefight.FirefightHost.run_c

    def test_posts(self):
        self.assertIn("firefight_cover_test: ok", self.run_c(["tests/firefight_cover_test.c"]))

    def test_wiring(self):
        h = read("src/firefight.h")
        self.assertIn("w->cover_count = ff_cover_place(w);", h)   # the posts before the scatter
        self.assertIn("if ((h & 0xffu) >= ff_scatter_share(w)) return p;", h)
        self.assertIn("#define FF_SCATTER_SHARE 80u", h)   # 70: the thinner scatter pays for the posts
        self.assertIn("#define FF_PROP_TRIS 4500u", h)     # b2: every prop drawn, the arena placed inside the drawn triangle budget (her "too many polygons")
        self.assertIn("#define FF_COVER_TRIS_SHARE 0.6f", h)   # the posts' share of it, a whole post or none
        self.assertIn("#define FF_COVER_GAP 0.0f", h)      # b2: a post's props touch (the 0.12 wu slot was narrower than a body)
        post = h[h.index("static inline unsigned ff_cover_place(ff_world_t *w) {"):]
        post = post[:post.index("\n}\n")]
        self.assertIn("if (!w->kind[k].valid || !w->kind[k].cover || !ff_cover_wt(w, k)) continue;", post)   # cover kinds only (70's flag), none an OUTPOST profile weighs 0
        self.assertIn("!ff_prop_spot_ok(w, &p) || ff_prop_clashes_upto(w, &p, first) || ff_post_clashes(w, &p, first, slot, i, placed)", post)


if __name__ == "__main__":
    unittest.main()
