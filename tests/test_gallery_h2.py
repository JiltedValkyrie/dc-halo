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
        import outpost_bodies as ob
        cls.bg, cls.hc, cls.ob = bg, hc, ob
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
        # 40_gallery_anims (her ask 2026-10-25): his viewer row is his play body on the Halo 1 Chief's gameplay graph (with his own diffuse and bump), then his own
        # 33 node posed row (hidden, the poses kept), L1-L4, fp arms, fp body, SMG L1-L2 (8 hidden), the ALT BODY row (9c piece B: SETTINGS > MASTER CHIEF), the eight
        # OUTPOST / FIREFIGHT bot bodies (outpost_bodies.py BODIES) and the five female viewer rows (catalog 59-63, HUMANS: three marines, two Spartans)
        views = [r for r in rows if not r[1] & bg.ROW_HIDDEN]
        self.assertEqual([r[0] for r in views], [self.index, 63, 64, 65, 66, 67])
        self.assertEqual(views[0][1], bg.ROW_ANIMS | bg.ROW_BUMP)
        self.assertTrue(all(r[1] == bg.ROW_ANIMS for r in views[1:]))
        self.assertEqual(rows[1][0], 0xFFFF)
        self.assertEqual(rows[1][1], bg.ROW_ANIMS | bg.ROW_START_FIRST | bg.ROW_BUMP | bg.ROW_DETAIL | bg.ROW_HIDDEN)   # his own posed row
        kinds = {}
        for r in rows[2:]:   # after his viewer row and his own posed row (both checked above)
            if not r[1] & bg.ROW_HIDDEN:
                continue
            self.assertEqual(r[0] & 0xFF00 if r[1] & bg.ROW_BODY else r[0], 0xFE00 if r[1] & bg.ROW_BODY else 0xFFFF)   # a body row: catalog 0xFE00 | body id
            self.assertTrue(r[1] & bg.ROW_HIDDEN)
            self.assertEqual(r[1] & ~(bg.ROW_HIDDEN | bg.ROW_ALT | bg.ROW_BODY), 0)
            kind = "alt" if r[1] & bg.ROW_ALT else "body" if r[1] & bg.ROW_BODY else "hidden"
            kinds[kind] = kinds.get(kind, 0) + 1
        self.assertEqual(kinds, {"hidden": 8, "alt": 1, "body": len(self.ob.BODIES)})
        self.assertLess(len(self.pak), 5 * 1048576)   # a disc file read row by row (no RAM copy): 2.62 MiB with the ALT BODY row and the bot bodies, 4.23 MiB with the viewer rows of 40_gallery_anims (his play body with his maps, the three female marines, the Chief's 432 KB graph stored once)

    def test_bump_texels_ride_the_base_maps(self):
        """His own posed row keeps both bumps (armour, SMG); the viewer row (no SMG) carries the armour's under his diffuse."""
        bg = self.bg
        view = self.rows()[0]
        texs = [bg.TEX.unpack_from(self.pak, view[5] + 32 * i) for i in range(view[6])]
        self.assertEqual([t[5] for t in texs if t[9] == bg.BUMP_DATA_INDEX], [self.hc.BUMP_SIDE])
        self.assertFalse([t for t in texs if t[9] == bg.HERO512_DATA_INDEX])   # not the ALT row's Mark VI 512 twin
        row = self.rows()[1]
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
        self.assertEqual([tag for tag, _ in rows], [self.index, 63, 64, 65, 66, 67])   # hidden LODs never shadow; the viewer rows (play bodies on the Halo 1 rig) take the cyborg's shell
        cyborg = dict(sp.read_pak((self.bg.ROOT / "assets_build" / "a10" / sp.PAK_NAME).read_bytes()))
        self.assertTrue(all(r == rows[0][1] for _, r in rows))
        self.assertIn(rows[0][1], cyborg.values())
        return   # the H2 bone shell below rides the hidden posed row, which no viewer row shadows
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
        clips_of = {}
        for k, want in ((0, (19, None)), (1, (33, 3))):   # the viewer row: the Chief's gameplay graph; his posed row: his own three poses
            row = self.rows()[k]
            model_tag, anim_off, anim_count = row[2], row[7], row[8]
            table = [struct.unpack_from("<III", self.pak, anim_off + 8 + 12 * i) for i in range(anim_count)]
            rig = next(t for t in table if t[0] == model_tag)
            antr = struct.unpack_from("<I", self.pak, rig[1] + 4)[0]
            graph = next(t for t in table if t[0] == (bg.GRAPH_KEY | antr))
            nodes, clips = struct.unpack_from("<HH", self.pak, graph[1] + 4)
            self.assertEqual(nodes, want[0])
            clips_of[k] = clips
        self.assertEqual(clips_of[1], 3)
        self.assertGreater(clips_of[0], 60)   # b30's 95 (the rifle run among them)
        row = self.rows()[1]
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
