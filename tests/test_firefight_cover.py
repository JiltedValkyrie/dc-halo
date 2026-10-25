"""FIREFIGHT cover posts (69, her second playtest item 20: "need more cover points"; Halo: DCE DEPARTURE): tests/firefight_cover_test.c on the plane and the BSP arenas, and the wiring."""
import unittest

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
        self.assertIn("#define FF_LIVE_TRIS 3000", h)      # the live budget is unchanged (her "too many polygons")
        post = h[h.index("static inline unsigned ff_cover_place(ff_world_t *w) {"):]
        post = post[:post.index("\n}\n")]
        self.assertIn("if (!w->kind[k].valid || !w->kind[k].cover || !ff_cover_wt(w, k)) continue;", post)   # cover kinds only (70's flag), none an OUTPOST profile weighs 0
        self.assertIn("!ff_prop_spot_ok(w, &p) || ff_prop_clashes(w, &p)", post)


if __name__ == "__main__":
    unittest.main()
