"""build_gallery.py with the Halo 2 Chief (H2_SOURCES, h2_chief.py): the pak rows of his entry and of its hidden rows, his own rig and pose graph,
the bump texels under the base maps' ids at BUMP_DATA_INDEX. Builds a gallery.pak with only that entry into a temporary folder (about 20 s); skips
without the user's Halo 2 maps (single_player_shared.map + mainmenu.map in export/h2/maps or DCE_H2_MAPS). The catalog row is added here when
src/gallery.h does not have it yet (the viewer's hidden last row is 40's piece)."""
import struct
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import h2map  # noqa: E402

HAVE_MAPS = all(h2map.find_map(n) for n in ("single_player_shared.map", "mainmenu.map"))
LABEL = "MASTER CHIEF (HALO 2)"


@unittest.skipUnless(HAVE_MAPS, "needs single_player_shared.map and mainmenu.map from the user's Halo 2 disc")
class H2Entry(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        import build_gallery as bg
        import h2_chief as hc
        cls.bg, cls.hc = bg, hc
        real = bg.catalog

        def catalog():
            rows = real()
            if not any(r["tag"] in bg.H2_SOURCES for r in rows):
                rows.append(dict(index=len(rows), tab="HEROES", sub=0, label=LABEL, tag=hc.MODEL_TAG, alt=None, maps=0))
            return rows
        bg.catalog = catalog
        cls.index = next(r["index"] for r in catalog() if r["tag"] in bg.H2_SOURCES)
        cls.label = next(r["label"] for r in catalog() if r["tag"] in bg.H2_SOURCES)
        try:
            with tempfile.TemporaryDirectory() as tmp:
                bg.main(["--only", cls.label, "--out", tmp])   # the real assets_build: the viewer patch (50a7609) reads a10 and b30 anims.json
                cls.pak = (Path(tmp) / "disc1" / "gallery.pak").read_bytes()
                cls.disc2 = (Path(tmp) / "disc2" / "gallery.pak").read_bytes()
                cls.proxies = (Path(tmp) / "disc1" / "gallery_shadow_proxy.pak").read_bytes()
                cls.proxies2 = (Path(tmp) / "disc2" / "gallery_shadow_proxy.pak").read_bytes()
        finally:
            bg.catalog = real

    def rows(self):
        n = struct.unpack_from("<I", self.pak, 8)[0]
        return [self.bg.ROW.unpack_from(self.pak, 64 + i * 64) for i in range(n)]

    def test_rows_and_flags(self):
        bg = self.bg
        rows = self.rows()
        self.assertEqual(self.pak, self.disc2)
        # his row + L1-L4, fp arms, fp body, SMG L1-L2 (8 hidden), the ALT BODY row (9c piece B: SETTINGS > MASTER CHIEF) and the seven OUTPOST / FIREFIGHT
        # bot bodies (9c bodies: male marine x3 heads, female marine x3 heads, female Spartan; outpost_bodies.py)
        self.assertEqual(len(rows), 17)
        self.assertEqual((rows[0][0], rows[0][1]), (self.index, bg.ROW_ANIMS | bg.ROW_START_FIRST | bg.ROW_BUMP | bg.ROW_DETAIL))
        kinds = {}
        for r in rows[1:]:
            self.assertEqual(r[0] & 0xFF00 if r[1] & bg.ROW_BODY else r[0], 0xFE00 if r[1] & bg.ROW_BODY else 0xFFFF)   # a body row: catalog 0xFE00 | body id
            self.assertTrue(r[1] & bg.ROW_HIDDEN)
            self.assertEqual(r[1] & ~(bg.ROW_HIDDEN | bg.ROW_ALT | bg.ROW_BODY), 0)
            kind = "alt" if r[1] & bg.ROW_ALT else "body" if r[1] & bg.ROW_BODY else "hidden"
            kinds[kind] = kinds.get(kind, 0) + 1
        self.assertEqual(kinds, {"hidden": 8, "alt": 1, "body": 7})
        self.assertLess(len(self.pak), 3 * 1048576)   # a disc file read row by row (no RAM copy): 2.62 MiB with the ALT BODY row and the seven bot bodies (about 0.73 MiB)

    def test_bump_texels_ride_the_base_maps(self):
        bg = self.bg
        row = self.rows()[0]
        tex_off, tex_count = row[5], row[6]
        texs = [bg.TEX.unpack_from(self.pak, tex_off + 32 * i) for i in range(tex_count)]   # tag, off, size, w, h, side, fmt, flags, mips, di, height
        bumps = [t for t in texs if t[9] == bg.BUMP_DATA_INDEX]
        self.assertEqual(len(bumps), 2)
        plain = {t[0]: t for t in texs if t[9] == 0}
        import convert_bitmaps as cbm
        for b in bumps:
            self.assertEqual(b[6], cbm.FMT_BUMP)
            self.assertIn(b[0], plain)   # the same local id as a base map of the entry
            self.assertNotEqual(plain[b[0]][6], cbm.FMT_BUMP)
        self.assertEqual(sorted(b[5] for b in bumps), [self.hc.SMG_BUMP_SIDE, self.hc.BUMP_SIDE])

    def test_custom_shadow_shell_is_packed_on_h2_bones_under_catalog_id(self):
        import shadow_proxy as sp
        self.assertEqual(self.proxies, self.proxies2)
        rows = sp.read_pak(self.proxies)
        self.assertEqual([tag for tag, _ in rows], [self.index])   # hidden LODs never shadow
        row = rows[0][1]
        nv, nt = sp.ROW_HEADER.unpack_from(row)
        points, bones, triangles = sp.load_proxy()
        self.assertEqual((nv, nt), (len(points), len(triangles)))
        self.assertEqual(len(row), sp.ROW_HEADER.size + nv * sp.ROW_VERTEX.size + nt * sp.ROW_TRIANGLE.size)
        h2_names = self.hc.load_poses()["nodes"]
        actual = []
        for i in range(nv):
            *_, node = sp.ROW_VERTEX.unpack_from(row, sp.ROW_HEADER.size + i * sp.ROW_VERTEX.size)
            self.assertLess(node, len(h2_names))
            actual.append("bip01 " + h2_names[node].replace("_", " "))
        self.assertCountEqual(actual, bones)   # encoded rows group vertices by target bone

    def test_own_rig_and_pose_graph(self):
        bg = self.bg
        row = self.rows()[0]
        model_tag, anim_off, anim_count = row[2], row[7], row[8]
        self.assertEqual(self.pak[anim_off:anim_off + 4], b"DCAP")
        table = [struct.unpack_from("<III", self.pak, anim_off + 8 + 12 * i) for i in range(anim_count)]
        rig = next(t for t in table if t[0] == model_tag)
        rig_blob = self.pak[rig[1]:rig[1] + rig[2]]
        self.assertEqual(rig_blob[:4], b"DCAR")
        antr = struct.unpack_from("<I", rig_blob, 4)[0]
        graph = next(t for t in table if t[0] == (bg.GRAPH_KEY | antr))
        dcn2 = self.pak[graph[1]:graph[1] + graph[2]]
        self.assertEqual(dcn2[:4], b"DCN2")
        nodes, clips = struct.unpack_from("<HH", dcn2, 4)
        self.assertEqual((nodes, clips), (33, 3))
        names = [dcn2[64 + ((nodes * 2 + 3) & ~3) + 48 * i:][:32].split(b"\0")[0].decode() for i in range(clips)]
        self.assertEqual(names, list(self.hc.CLIP_NAMES))


if __name__ == "__main__":
    unittest.main()
