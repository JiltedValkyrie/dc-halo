"""b2 prop fixes (her report 2026-10-26, v0.3.8 Build 2: props pop in, stuck in props; Halo: DCE DEPARTURE, FIREFIGHT / OUTPOST only): tests/firefight_props_live_test.c (every prop live inside the
drawn triangle budget with the real b30 / c40 kinds, the body's gap between props, no unstick ping-pong between two props, heights from each prop's floor, the octagon body shape) and the level.c wiring."""
import unittest

import sys as _sys
from pathlib import Path as _Path
_sys.path.insert(0, str(_Path(__file__).resolve().parent))   # tests/ siblings import each other by module name (python -m unittest tests.X)
import test_firefight
from test_firefight import read


class PropsLive(unittest.TestCase):
    run_c = test_firefight.FirefightHost.run_c

    def test_host(self):
        out = self.run_c(["tests/firefight_props_live_test.c"])
        self.assertIn("firefight_props_live_test: ok", out)
        self.assertIn("0 turned back", out)

    def test_wiring(self):
        level = read("src/level.c")
        h = read("src/firefight.h")
        self.assertIn("_Static_assert(FF_BODY_R == COLL_RADIUS", level)
        self.assertIn("const unsigned drawn = ff_drawn_shape(m, row->roll, cx, cy, d->oct);", level)   # the budget counts the DRAWN tier, the body is its octagon
        self.assertIn("pos[2] = p->fz - d->z0;", level)                                                   # draw and collision on the prop's own floor
        self.assertIn("2 * VEHICLE_MAX + (firefight_mode ? FF_PROPS_ALL : 0) + (mp_mode ? MP_ART_PLACE : 0) + (skull_art_tag != UINT32_MAX ? SKULL_ART_PLACE : 0);", level)                   # a placement slot for every prop
        unstick = level[level.index("static void firefight_unstick(void) {"):]
        unstick = unstick[:unstick.index("\n}\n")]
        self.assertIn("if (amove_on()) {", unstick)                    # the OpenCE mover pushes a pill out itself
        self.assertIn("firefight_unstick_sweep(c, out, player_head, 1)", unstick)
        self.assertIn("ff_world.skip_props = 1;", level)
        self.assertIn("PROPS live %u/%u tris %u", level)
        self.assertIn("if (firefight_mode) stuck_watch_player(before, feet, move, dt, 0.0f);", level)   # the flat arenas' fallback mover has a STUCK line too
        self.assertIn("FF UNSTICK player %u ticks", level)
        upd = h[h.index("static inline int ff_props_update(ff_world_t *w, float px, float py) {"):]
        upd = upd[:upd.index("\n}\n")]
        self.assertIn("if (!p->live) { p->live = 1; changed = 1; }", upd)   # no live set: every placed prop
        self.assertNotIn("p->live = 0", upd)
        self.assertIn("#define FF_PROP_GAP (2.0f * FF_BODY_R + 0.1f)", h)
        self.assertIn("la[2] = a[2] - p->fz; lb[2] = b[2] - p->fz;", h)
        self.assertIn("if (w->skip_props) return found;", h)


if __name__ == "__main__":
    unittest.main()
