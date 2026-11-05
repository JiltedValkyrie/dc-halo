"""F-MP-DCO-TOUCH (Lead GO 2026-11-04, her wizard / beavercreek missing wall): tools/assets/dco_touch.py ORs every cluster a chunk's triangles touch (centroid +- 0.05 / 0.2 wu
along the face normal, the runtime's cluster_at rule) into the chunk's .dco owners. MP maps only (build_map.steps), chained after bsp / collision, and checked by
verify_build_inputs for a staged match map. Synthetic fixture: a two cluster BSP split at x = 0, no bake, no ISO."""
import struct
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tools"))
import build_map  # noqa: E402
import dco_touch  # noqa: E402
import mp_maps  # noqa: E402
import verify_build_inputs as vbi  # noqa: E402

try:
    import numpy  # noqa: F401
except ImportError:   # the bake machine has it
    numpy = None


def write_fixture(bsp, short="fix", owners=(0b01, 0b01)):
    """Two clusters split by the plane x = 0 (x < 0: cluster 0). Chunk 0: a triangle at x = -0.1 facing +x (0.2 wu from cluster 1). Chunk 1: one at x = -5 (far from the border)."""
    verts = [(-0.1, 0, 0), (-0.1, 1, 0), (-0.1, 0, 1), (-5.0, 0, 0), (-5.0, 1, 0), (-5.0, 0, 1)]
    vb = b"".join(struct.pack("<8f", *v, 0, 0, 0, 0, 0) for v in verts)
    ib = struct.pack("<8H", 3, 0, 1, 2, 3, 0, 1, 2)
    chunks = struct.pack("<HHIIII6f4x", 0, 0, 0, 4, 0, 3, 0, 0, 0, 0, 0, 0) + struct.pack("<HHIIII6f4x", 1, 0, 4, 4, 3, 3, 0, 0, 0, 0, 0, 0)
    offs = (128, 160, 224, 320, 512, 528, 528)
    head = struct.pack("<4sI7I6fI7I", b"DCBS", 6, 1, 2, 2, 6, 8, 0, 0, 0, 0, 0, 0, 0, 0, 0xFFFFFFFF, *offs)
    dcb = head + bytes(128 - len(head)) + bytes(32) + bytes(64) + chunks + bytes(320 - 224 - len(chunks)) + vb + ib
    assert len(dcb) == 512 + len(ib)
    (bsp / f"{short}.dcb").write_bytes(dcb)
    (bsp / f"{short}.dco").write_bytes(dco_touch.pack_owners(list(owners)))
    nodes = struct.pack("<3I", 0, LEAF0, LEAF1)
    planes = struct.pack("<4f", 1.0, 0.0, 0.0, 0.0)
    (bsp / f"{short}.dcc").write_bytes(b"DCCB" + struct.pack("<III", 4, 1, 1) + nodes + bytes(4) + planes + struct.pack("<4I", 0, 0, 0, 0))
    (bsp / f"{short}.dcv").write_bytes(b"DCPV" + struct.pack("<II", 2, 1) + struct.pack("<2I", 3, 3) + b"DCLF" + struct.pack("<I", 2) + struct.pack("<2h", 0, 1))


LEAF0, LEAF1 = 0x80000000 | 0, 0x80000000 | 1   # back (x < 0) -> leaf 0 = cluster 0; front -> leaf 1 = cluster 1


@unittest.skipUnless(numpy, "needs numpy")
class DcoTouchFixture(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.bsp = Path(self.tmp.name)
        write_fixture(self.bsp)

    def tearDown(self):
        self.tmp.cleanup()

    def test_the_gap_is_found(self):
        self.assertEqual(dco_touch.gaps(self.bsp, "fix"), [(0, 1)])   # chunk 0 touches cluster 1 at +0.2 wu; chunk 1 stays inside cluster 0

    def test_touch_closes_it_and_is_idempotent(self):
        before = (self.bsp / "fix.dco").read_bytes()
        self.assertEqual(dco_touch.touch(self.bsp, "fix"), (2, 1, 1))
        after = (self.bsp / "fix.dco").read_bytes()
        self.assertEqual(len(after), len(before))   # DCO2 size is fixed by the chunk count: disc / RAM unchanged
        self.assertEqual(dco_touch.read_owners(self.bsp / "fix.dco", 2), [0b11, 0b01])
        self.assertEqual(dco_touch.gaps(self.bsp, "fix"), [])
        self.assertEqual(dco_touch.touch(self.bsp, "fix"), (2, 0, 0))
        self.assertEqual((self.bsp / "fix.dco").read_bytes(), after)

    def test_only_grows(self):
        write_fixture(self.bsp, owners=(0b100, 0b01))   # a bit the convert_bsp rule set (cluster 2) is kept
        dco_touch.touch(self.bsp, "fix")
        self.assertEqual(dco_touch.read_owners(self.bsp / "fix.dco", 2), [0b111, 0b01])

    def test_check_mode_writes_nothing(self):
        before = (self.bsp / "fix.dco").read_bytes()
        with mock.patch.object(dco_touch, "ROOT", Path(self.tmp.name) / "tree"):
            (dco_touch.ROOT / "assets_build" / "m" / "bsp").mkdir(parents=True)
            write_fixture(dco_touch.ROOT / "assets_build" / "m" / "bsp")
            self.assertEqual(dco_touch.main(["--map", "m", "--check"]), 1)
            self.assertEqual(dco_touch.main(["--map", "m"]), 0)
            self.assertEqual(dco_touch.main(["--map", "m", "--check"]), 0)
        self.assertEqual((self.bsp / "fix.dco").read_bytes(), before)

    def test_verify_build_inputs_flags_a_staged_match_map(self):
        root = Path(self.tmp.name) / "vb"
        disc, built = root / "disc", root / "built"
        (disc / "wizard").mkdir(parents=True)
        (disc / "wizard" / "mpgame.bin").write_bytes(b"x")
        (built / "wizard" / "bsp").mkdir(parents=True)
        write_fixture(built / "wizard" / "bsp")
        bad, _warn = vbi.check(disc, built, ROOT)
        mine = [b for b in bad if "touch a cluster the owner mask lacks" in b]
        self.assertEqual(len(mine), 1, bad)
        self.assertIn("--only dco-touch", mine[0])
        dco_touch.touch(built / "wizard" / "bsp", "fix")
        bad, _warn = vbi.check(disc, built, ROOT)
        self.assertFalse([b for b in bad if "owner mask" in b], bad)


class DcoTouchBake(unittest.TestCase):
    def test_pack_matches_convert_bsp(self):
        text = (ROOT / "tools/assets/convert_bsp.py").read_text(encoding="utf-8")
        self.assertIn('struct.pack("<4Q", *[(o >> (64 * k)) & 0xFFFFFFFFFFFFFFFF for k in range(OWNER_WORDS)])', text)
        self.assertIn('out = [b"DCO2", struct.pack("<I", len(owners))]', text)
        self.assertEqual(dco_touch.pack_owners([1, (1 << 255) | 2]), b"DCO2" + struct.pack("<I", 2) + struct.pack("<4Q", 1, 0, 0, 0) + struct.pack("<4Q", 2, 0, 0, 1 << 63))

    def test_only_the_mp_maps_run_it_after_collision(self):
        for name in mp_maps.MP_MAPS:
            table = build_map.steps(name)
            order = list(table)
            self.assertEqual(table["dco-touch"], ["tools/assets/dco_touch.py", "--map", name], name)
            self.assertGreater(order.index("dco-touch"), order.index("collision"), name)
            self.assertGreater(order.index("dco-touch"), order.index("bsp"), name)
        for name in build_map.BUILDABLE:
            if name not in mp_maps.MP_MAPS:
                self.assertNotIn("dco-touch", build_map.steps(name), name)
        for name in ("a10", "a30", "a50", "b30"):
            self.assertNotIn("dco-touch", build_map.steps(name))
            self.assertEqual(build_map.steps(name)["bsp"], ["tools/assets/convert_bsp.py", "--map", name])
        text = (ROOT / "tools/assets/convert_bsp.py").read_text(encoding="utf-8")
        self.assertNotIn("dco_touch", text)   # the campaign converter is untouched

    def test_a_bsp_or_collision_rebake_chains_it(self):
        ran = []
        with mock.patch.object(build_map, "run", lambda command: ran.append(command[0])), mock.patch.object(build_map, "record_bake", lambda *a: None), \
                mock.patch.object(build_map, "check_cs_patch", lambda name: None):
            for only in (["bsp"], ["collision"], ["bsp", "dco-touch"], ["models"]):
                ran.clear()
                build_map.build("wizard", only=only)
                want = "tools/assets/dco_touch.py" in ran
                self.assertEqual(want, only != ["models"], only)
                self.assertLessEqual(ran.count("tools/assets/dco_touch.py"), 1, only)
            ran.clear()
            build_map.build("a30", only=["bsp"])
            self.assertEqual(ran, ["tools/assets/convert_bsp.py"])   # a campaign map never chains it

    def test_verify_mirror_of_the_match_maps(self):
        self.assertEqual(tuple(mp_maps.MP_MAPS), vbi.MP_CE_MAPS)


if __name__ == "__main__":
    unittest.main()
