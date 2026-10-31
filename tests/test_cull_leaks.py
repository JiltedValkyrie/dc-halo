"""Placement and portal cull leaks (src/level.c, docs/archive/graphics/CULLING.md "Cull leaks"). These are SOURCE PINS: the wiring is read from src/level.c.
The walks themselves are run on the host in tests/test_visibility.py (CullWalkRuntime: A1, A3; the F3 case in the overlapping-rooms harness).

F1: a portal walk budget overrun keeps the rectangles of the finished walks; the PVS clusters the walk did not finish (or refused, A1) get the
whole screen. It no longer switches portal_rects_on off for the frame. OpenCE structure_visibility_traverse_cluster
(structure_visibility.c:1745-1820) has no depth or visit cap; OpenCE's only cap is MAXIMUM_RENDERED_CLUSTERS = 128 (render/render.h:25, checked at
structure_visibility.c:1679 and :1951). The port's own caps (PORTAL_DEPTH 16, PORTAL_WALK_MAX 4096) are departures.
"""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")


def func_body(name, start_pat):
    """Text from the line matching start_pat to the closing brace at column 0 that ends that function."""
    m = re.search(start_pat, LEVEL, re.M)
    assert m, name
    end = LEVEL.index("\n}\n", m.start())
    return LEVEL[m.start():end]


class PortalWalkOverrun(unittest.TestCase):
    def test_walk_open_flag_declared_and_reset_per_frame(self):
        self.assertIn("static uint8_t walk_open[256];", LEVEL)
        body = func_body("compute_visibility", r"^static void compute_visibility\(void\)")
        self.assertIn("memset(walk_open, 0, sizeof(walk_open));", body)

    def test_walk_marks_entry_and_clears_only_on_normal_return(self):
        body = func_body("portal_walk", r"^static void portal_walk\(")
        entry = body.index("walk_open[ci] = 1;")
        self.assertLess(entry, body.index("PORTAL_WALK_MAX"))
        self.assertTrue(body.rstrip().endswith("if (!portal_incomplete)\n        walk_open[ci] = 0;"))

    def test_refused_walk_marks_skipped_and_is_taken_whole(self):
        """A1: a walk refused after the overrun (portal_incomplete) must not leave its cluster narrow."""
        self.assertIn("static uint8_t walk_skipped[256];", LEVEL)
        body = func_body("portal_walk", r"^static void portal_walk\(")
        self.assertIn("if (portal_incomplete) {", body)
        self.assertIn("walk_skipped[ci] = 1;", body)
        self.assertLess(body.index("walk_skipped[ci] = 1;"), body.index("PORTAL_WALK_MAX"))
        cv = func_body("compute_visibility", r"^static void compute_visibility\(void\)")
        self.assertIn("memset(walk_skipped, 0, sizeof(walk_skipped));", cv)
        self.assertIn("pvs_set[c] && (!has_rect[c] || walk_open[c] || walk_skipped[c])", cv)

    def test_degenerate_portal_is_traversed_not_skipped(self):
        """A3: a portal with fewer than three corners is walked with the whole screen, never `continue`d."""
        body = func_body("portal_walk", r"^static void portal_walk\(")
        loop_head = body[body.index("const bsp_portal *pt ="):body.index("float q[16][3]")]
        self.assertNotIn("vert_count < 3", loop_head)
        self.assertIn("if (pt->vert_count < 3) {", body)
        self.assertIn("nr[0] = -1.0f; nr[1] = -1.0f; nr[2] = 1.0f; nr[3] = 1.0f;", body)

    def test_overrun_keeps_rects_and_does_not_disable_them(self):
        body = func_body("compute_visibility", r"^static void compute_visibility\(void\)")
        start = body.index("if (portal_incomplete) {")
        end = body.index("memcpy(visible, has_rect, sizeof(visible));")
        block = body[start:end]
        self.assertIn("prof_portal_overruns++;", block)
        self.assertNotIn("portal_rects_on = 0", block)
        self.assertIn("pvs_set[c] && (!has_rect[c] || walk_open[c] || walk_skipped[c])", block)
        self.assertIn("memcpy(cluster_rect[c], screen, sizeof(float) * 4);", block)
        self.assertIn("has_rect[c] = 1;", block)

    def test_overrun_branch_has_no_other_portal_rects_off(self):
        body = func_body("compute_visibility", r"^static void compute_visibility\(void\)")
        self.assertEqual(body.count("portal_rects_on = 0"), 0)

    def test_caps_unchanged_and_documented(self):
        self.assertIn("#define PORTAL_DEPTH 16", LEVEL)
        self.assertIn("#define PORTAL_WALK_MAX 4096", LEVEL)


class DoorLeakClusterTest(unittest.TestCase):
    """A4 (the F2 narrowing was reverted): a leaked object (portal_door.h leak rule) skips the cluster test AND the rectangle test. The F2
    version skipped the cluster test only for objects reaching the gated portal's clusters, so a leaked prop missing them got the cluster test
    and POPPED when the door flipped. door_gate_clusters is gone."""

    def test_no_per_portal_cluster_mask_left(self):
        self.assertNotIn("door_gate_clusters", LEVEL)
        self.assertNotIn("leaked_cluster", LEVEL)

    def test_leaked_object_skips_cluster_and_rect_tests(self):
        body = func_body("draw_models", r"^static void draw_models\(")
        self.assertIn("if (!cine_actor && !m->distant && !leaked && (has_cluster ? !any :", body)
        self.assertNotIn("!leaked_cluster", body)
        self.assertIn("if (!cine_actor && !m->distant && !leaked && has_cluster && portal_rects_on && !placement_in_rects(", body)


class CameraLeafTest(unittest.TestCase):
    """F3: a camera in no leaf keeps the last valid home cluster (OpenCE find_camera)."""

    def test_last_home_declared_reset_and_used(self):
        self.assertIn("static int cam_home_last = -1;", LEVEL)
        body = func_body("compute_visibility", r"^static void compute_visibility\(void\) \{")
        self.assertIn("if (home >= 0) cam_home_last = home;", body)
        # A5: only the normal gameplay camera reuses it (walk mode, no cutscene, no scripted camera); fly and cutscene cameras keep every cluster
        self.assertIn("else if (cam_home_last >= 0 && walk_mode && !cinema_mode && !(scam.on && scam.have)) home = cam_home_last;", body)
        self.assertLess(body.index("home = cluster_at(cam);"), body.index("inside_any = home >= 0;"))
        self.assertIn("leaf_cluster_count = 0; cam_home_last = -1;", LEVEL)


class C1ProbeTest(unittest.TestCase):
    """C1: VERBOSE-only probe for model tag 2639 (scenery c_storage). Off in every other row; one line per second per placement."""

    def test_probe_is_compile_time_opt_in(self):
        """A6: the probe does not ship: its declarations and its call are inside #ifdef HALO_CULL_PROBE (off by default)."""
        start = LEVEL.index("#define C1_TAG 2639u")
        self.assertIn("#ifdef HALO_CULL_PROBE\n#define C1_TAG 2639u", LEVEL)
        self.assertLess(LEVEL.rindex("#ifdef HALO_CULL_PROBE", 0, start), start)
        self.assertIn("#endif /* HALO_CULL_PROBE */", LEVEL)
        self.assertIn("#define C1_SLOTS 256u", LEVEL)
        self.assertIn("static c1_slot_t c1_slot[C1_SLOTS];", LEVEL)
        self.assertIn("c1_slot_t *c = &c1_slot[k & (C1_SLOTS - 1u)];", LEVEL)
        self.assertNotIn("c1_slot[8]", LEVEL)
        self.assertNotIn("k & 7u", LEVEL)

    def test_probe_declared_and_verbose_only(self):
        self.assertIn("#define C1_TAG 2639u", LEVEL)
        self.assertIn("static void c1_debug_line(uint32_t k, const placement_t *pl, uint32_t any, int leaked, int has_cluster, float dist2) {", LEVEL)
        body = func_body("c1_debug_line", r"^static void c1_debug_line\(")
        self.assertIn("gameplay.tick / 30u", body)
        self.assertIn("if (c->key == k + 1 && c->sec == sec) return;", body)
        self.assertIn("C1 pl %lu cluster %d reach", body)
        self.assertIn("rects %d dist %.1f", body)

    def test_call_site_gated_by_verbose_and_tag(self):
        body = func_body("draw_models", r"^static void draw_models\(int translucent\) \{")
        self.assertIn("#ifdef HALO_CULL_PROBE\n            if (show_stats == 2 && m->tag == C1_TAG && !translucent) c1_debug_line((uint32_t)k, pl, any, leaked, has_cluster, dist2);", body)
        # the call sits inside the cull block, after the rectangle test
        self.assertLess(body.index("placement_in_rects(pl, m->radius * pl->scale)"), body.index("c1_debug_line((uint32_t)k"))


if __name__ == "__main__":
    unittest.main()
