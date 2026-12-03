"""DREAMCAST MAGIC gallery.pak (tools/assets/build_gallery.py, src/level.c gallery_pak_open / gallery_load_entry): the renumbering of tag ids, the pak layout and,
when the Xbox ISO and the built maps are there, a real build of the Chief (Halo's super high, authored maps) and Cortana (the Halo 2 package)."""
import json
import struct
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import build_gallery as bg  # noqa: E402
import env_reflect as er  # noqa: E402
import halotags as ht  # noqa: E402

LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8")


def synthetic_blob():
    """A DCMD header with the three tables that name tags: 2 shaders, 2 detail rows, 1 env row (a ring one with a mask tag)."""
    b = bytearray(512)
    b[0:4] = b"DCMD"
    struct.pack_into("<8H", b, 4, 1, 0, 1, 1, 2, 1, 1, 2)   # nodes markers regions perms shaders geoms parts version
    offs = [96, 96, 96, 96, 128, 160, 160, 160, 160]   # nodes regions perms markers shaders geoms parts vertices indices
    struct.pack_into("<9I", b, 36, *offs)
    struct.pack_into("<II", b, 72, 192, 2)   # detail table
    struct.pack_into("<II", b, 80, 256, 1)   # env table
    struct.pack_into("<IHHII", b, 128, 11, 0, 0, 21, 0)         # shader 0: shader tag 11, base bitmap 21
    struct.pack_into("<IHHII", b, 144, 12, 0, 0, 0xFFFFFFFF, 0)  # shader 1: no base map
    struct.pack_into("<I", b, 192, 31)           # detail row 0: bitmap tag 31
    struct.pack_into("<I", b, 212, 0xFFFFFFFF)   # detail row 1: none
    struct.pack_into("<I", b, 256, 41)           # env row: sphere map tag 41
    struct.pack_into("<I", b, 256 + 52, bg.rs.ENV_LEVEL_RING | (51 << 8))   # ... and a ring mask tag 51 in ext
    return bytes(b)


class RenumberTests(unittest.TestCase):
    def test_layout_constants(self):
        self.assertEqual(bg.ROW.size, 64)
        self.assertEqual(bg.TEX.size, 32)
        self.assertLess(bg.LOCAL_BASE + 4096, 1 << 24)   # the env record's mask tag field is 24 bits
        self.assertGreater(bg.LOCAL_BASE, 0x10000)        # above every map's tag ids

    def test_every_row_has_its_own_id_space(self):
        # B1a (2026-10-26): every row of gallery.pak has its own span of ids, so a holder and its held weapon never share one
        # (the rifle took the Chief's 512 map, the sword the Elite's, through find_entry's first match)
        self.assertLessEqual(bg.row_id_base(bg.ROW_ID_ROWS - 1) + bg.ROW_ID_SPAN, 0xC00000)   # the last span ends at the outpost body base
        spans = [(bg.row_id_base(n), bg.row_id_base(n) + bg.ROW_ID_SPAN) for n in range(bg.ROW_ID_ROWS)]
        for (a0, a1), (b0, b1) in zip(spans, spans[1:]):
            self.assertLessEqual(a1, b0)
        self.assertEqual(bg.row_id_base(0), bg.LOCAL_BASE)
        with self.assertRaises(ValueError):
            bg.row_id_base(bg.ROW_ID_ROWS)
        # a row's ids stay inside its span, and the same source tag in two rows gets two ids
        blob = synthetic_blob()
        first, second = bg.Ids(bg.row_id_base(3), bg.row_id_base(3) + bg.ROW_ID_SPAN), bg.Ids(bg.row_id_base(4), bg.row_id_base(4) + bg.ROW_ID_SPAN)
        a, b = bg.renumber(blob, first), bg.renumber(blob, second)
        self.assertTrue(all(bg.row_id_base(3) <= i < bg.row_id_base(3) + bg.ROW_ID_SPAN for i in bg.bitmap_ids(a)))
        self.assertTrue(set(bg.bitmap_ids(a)).isdisjoint(bg.bitmap_ids(b)))

    def test_a_row_past_its_span_is_refused(self):
        ids = bg.Ids(0, 2)
        ids(10); ids(11)
        with self.assertRaises(SystemExit):
            ids(12)

    def test_ids_found_and_renumbered(self):
        blob = synthetic_blob()
        self.assertEqual(bg.bitmap_ids(blob), {21, 31, 41, 51})
        ids = bg.Ids(bg.LOCAL_BASE)
        out = bg.renumber(blob, ids)
        self.assertEqual(len(out), len(blob))
        new = bg.bitmap_ids(out)
        self.assertEqual(len(new), 4)
        self.assertTrue(all(bg.LOCAL_BASE <= i < (1 << 24) for i in new), new)
        sh, n, *_ = bg.sections(out)
        self.assertEqual(struct.unpack_from("<I", out, sh + 8)[0], ids.map[21])            # the base map
        self.assertTrue(bg.LOCAL_BASE <= struct.unpack_from("<I", out, sh)[0] < (1 << 24))   # the shader tag too: no name from any index
        self.assertEqual(struct.unpack_from("<I", out, sh + 16 + 8)[0], 0xFFFFFFFF)         # none stays none
        self.assertEqual(struct.unpack_from("<I", out, 256 + 52)[0] & 255, bg.rs.ENV_LEVEL_RING)
        self.assertEqual(struct.unpack_from("<I", out, 256 + 52)[0] >> 8, ids.map[51])
        self.assertEqual(bg.renumber(blob, bg.Ids(bg.LOCAL_BASE)), out)

    def test_budget_rows(self):
        """The 58 catalog entries stay within 40 MB, the Halo 2 group is added on top and the whole pak within 42 (the lead's ruling 2026-10-22); the build prints both."""
        self.assertEqual((bg.ISO_BUDGET_MB, bg.TOTAL_CAP_MB), (40, 42))
        src = (ROOT / "tools/assets/build_gallery.py").read_text(encoding="utf-8")
        self.assertIn('budget: catalog {used:.2f} of {pak_budget:g} MB, Halo 2 group {h2_used:.2f} MB, total {used + h2_used:.2f} of {TOTAL_CAP_MB:g} MB cap', src)
        self.assertIn("over the {TOTAL_CAP_MB} MB cap", src)

    def test_catalog_is_the_viewer_table(self):
        cat = bg.catalog()
        self.assertEqual(len(cat), 69)   # (the flamethrower row left 2026-11-18, her call) the 58 + the Halo 2 Chief egg (a blank last row of HEROES, 66's entry) + the three OUTPOST female marines and the two female Spartans (HUMANS, her asks 2026-10-25) + the four b30 holo displays (PROPS, 2026-10-30)
        ready = [e["label"] for e in cat if (e["label"] in bg.READY or e["tab"] in bg.READY_TABS) and e["label"] not in bg.DEFERRED]
        self.assertEqual(len(ready), 69)   # 23 characters + the ring (G1b), 10 vehicles (G1c), 12 weapons and 15 props (G1d, + the holo displays): the whole catalog
        self.assertEqual(sum(1 for e in cat if e["tab"] == "VEHICLES" and e["label"] in ready), 10)
        self.assertEqual([e["index"] for e in cat], list(range(69)))
        self.assertEqual([e["index"] for e in cat if e["tag"] in bg.BODY_VIEWS], [64, 65, 66, 67, 68])   # last: no index before them moves
        self.assertIn("CORTANA", [e["label"] for e in cat])
        self.assertIn("CORTANA", bg.PACKAGES)

    def test_runtime_reads_what_the_builder_writes(self):
        self.assertIn("DCGP", LEVEL)
        self.assertIn("sizeof(gallery_row_t) == 64", LEVEL)
        self.assertIn("GALLERY_PAK_MARK", LEVEL)
        upload = LEVEL[LEVEL.index("static pvr_ptr_t upload_texture"):]
        upload = upload[:upload.index("\n}\n")]
        self.assertIn("FILE *src = upload_src(e);", upload)   # upload once (5db13719): the source pick moved into upload_src, which the dedup compare reads the owner through too
        pick = LEVEL[LEVEL.index("static FILE *upload_src(const pak_texture *e) {"):]
        pick = pick[:pick.index("\n}\n")]
        self.assertIn("e->pad[1] == GALLERY_PAK_MARK && gallery_pak_file ? gallery_pak_file : pak", pick)   # every other texture reads the map's pak
        slot = LEVEL[LEVEL.index("static model_t *load_slot(FILE *pakf, const uint32_t *table, uint32_t slot, uint32_t anim_key) {"):]
        slot = slot[:slot.index("\n}\n")]
        self.assertIn("gallery_name_override ? gallery_name_override : asset_tag_name(m->tag)", slot)
        load = LEVEL[LEVEL.index("static int gallery_load_entry"):]
        load = load[:load.index("\n}\n")]
        self.assertIn("gallery_name_override = NULL;", load)   # off again before anything else loads
        self.assertIn("gallery_row_of(index)", load)
        self.assertEqual((bg.ROW_ANIMS, bg.ROW_START_FIRST, bg.ROW_HIDDEN, bg.ROW_BUMP), (1, 2, 4, 8))
        self.assertIn("NO BUMP MAP EXISTS FOR THIS MODEL ON THE XBOX", LEVEL)
        self.assertIn("GALLERY_ROW_BUMP", LEVEL)
        self.assertIn("GALLERY_ROW_START_FIRST) && !start && clips > 0", LEVEL)
        self.assertIn("flags & GALLERY_ROW_HIDDEN", LEVEL)
        self.assertIn("sizeof(gallery_var_t) == 48", LEVEL)
        self.assertEqual(bg.VAR.size, 48)
        self.assertIn("gallery_vars[gallery_var_cur]", LEVEL[LEVEL.index("static void gallery_model_pass"):])   # the COLOUR row's variant reaches the draw


class TiledMaskTests(unittest.TestCase):
    def test_a_part_with_uv_outside_0_1_builds(self):
        """The viewer reflects every cube shader (build_gallery), so env_reflect.part_vertex_mask meets parts whose uv tile past 1 (the pistol, the lifepod):
        the mask fit used to index 488 of a 256 px mask. Tiled uv sample the mask with wrap; uv inside 0..1 keep the fit."""
        import numpy as np
        red = (np.arange(256 * 256).reshape(256, 256) % 251).astype(np.uint8)
        saved = er.reflection_mask
        er.reflection_mask = lambda m, soso: red
        try:
            v = np.zeros(4, dtype=[("uv", "<i2", 2)])
            v["uv"] = [[0, 0], [32767, 0], [32767, 32767], [0, 32767]]
            soso = {"map u scale": 1.0, "map v scale": 1.0}
            tris = np.array([[0, 1, 2], [0, 2, 3]])
            tiled = er.part_vertex_mask(None, soso, v, tris, 1.9, 1.9)   # uv up to 1.9
            self.assertEqual(tiled.shape, (4,))
            self.assertEqual(tiled.dtype, np.uint8)
            wrapped = er.part_vertex_mask(None, soso, v, tris, 0.9, 0.9)   # inside 0..1: the fit, no wrap
            self.assertEqual(wrapped.shape, (4,))
            neg = er.part_vertex_mask(None, {"map u scale": -1.0, "map v scale": 1.0}, v, tris, 1.0, 1.0)   # a mirrored map
            self.assertEqual(neg.shape, (4,))
            wide = (np.arange(512 * 256).reshape(256, 512) % 251).astype(np.uint8)   # a mask that is not square: 512 wide, 256 high
            er.reflection_mask = lambda m, soso: wide
            self.assertEqual(er.part_vertex_mask(None, soso, v, tris, 1.0, 1.0).shape, (4,))
            tall = np.ascontiguousarray(wide.T)   # 256 wide, 512 high
            er.reflection_mask = lambda m, soso: tall
            self.assertEqual(er.part_vertex_mask(None, soso, v, tris, 1.0, 1.0).shape, (4,))
        finally:
            er.reflection_mask = saved


class RealBuildTests(unittest.TestCase):
    """The Chief and Cortana, built for real (a few seconds). Skipped without the Xbox ISO, the tag definitions or the built a10."""
    @classmethod
    def setUpClass(cls):
        cfg = ht.config()
        if not cfg.get("HALO_XISO") or not Path(cfg["HALO_XISO"]).is_file() or not (ht.DEFS.is_dir()):
            raise unittest.SkipTest("no Xbox ISO / tag definitions")
        if not (ROOT / "assets_build/a10/models.pak").is_file():
            raise unittest.SkipTest("a10 not built")
        cls.tmp = tempfile.TemporaryDirectory()
        bg.main(["--only", "MASTER CHIEF,CORTANA,ELITE,PISTOL,PLASMA RIFLE", "--variants-first-map", "--out", cls.tmp.name])
        cls.disc1 = Path(cls.tmp.name, "disc1", "gallery.pak").read_bytes()
        cls.report = json.loads(Path(cls.tmp.name, "gallery.json").read_text())

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def rows(self):
        d = self.disc1
        self.assertEqual(d[:4], b"DCGP")
        version, count = struct.unpack_from("<II", d, 4)
        self.assertEqual((version, count), (1, 5))
        return [dict(zip(("catalog", "flags", "model_tag", "model_off", "model_size", "tex_off", "tex_count", "anim_off", "anim_count", "var_off", "map", "var_count"),
                         bg.ROW.unpack_from(d, 64 + i * 64))) for i in range(count)]

    def test_both_discs_hold_the_same_pak(self):
        self.assertEqual(Path(self.tmp.name, "disc2", "gallery.pak").read_bytes(), self.disc1)

    def test_chief_is_the_real_campaign_chief(self):
        # her word 2026-10-30 (FEATURE_GAPS F77): MASTER CHIEF is a PACKAGE entry, a10's built blob with its tiers (the hand cut super high at Xtreme), no longer Halo's own super high built from the tags (2256 vertices)
        chief = next(r for r in self.report if r["label"] == "MASTER CHIEF")
        self.assertIsNone(chief["triangles"])            # a package entry: the blob as built, no geometry census
        self.assertEqual(chief["map"], "a10")
        sides = sorted(m["side"] for m in chief["maps"])
        self.assertIn(512, sides)                        # the 512 px twin is the base map's picture
        self.assertTrue(any(m.get("data_index") == bg.MASK_DATA_INDEX for m in chief["maps"]))   # the grey mask entry of the cutscene mask pass
        baked = [r for r in self.rows() if r["flags"] & bg.ROW_BAKED]
        self.assertEqual(len(baked), 1)                  # one row is the baked Chief: level.c draws him as a baked scene
        base = max(chief["maps"], key=lambda m: m["side"])
        self.assertTrue(base["vq"])                      # every gallery map is VQ (RAW_BUDGET_DEFAULT 0, her ruling 2026-10-25); only the 128 px sphere maps and bump maps stay raw
        self.assertLessEqual(chief["map_bytes"], 1100 * 1024)

    def test_every_tag_the_blob_names_has_a_row_and_every_offset_is_inside(self):
        d = self.disc1
        for r in self.rows():
            blob = d[r["model_off"]:r["model_off"] + r["model_size"]]
            self.assertEqual(blob[:4], b"DCMD")
            self.assertGreaterEqual(r["model_tag"], bg.LOCAL_BASE)
            have = set()
            for i in range(r["tex_count"]):
                tag, off, size, w, h, side, fmt, flags, mips, di, height = bg.TEX.unpack_from(d, r["tex_off"] + i * 32)
                have.add(tag)
                self.assertGreaterEqual(tag, bg.LOCAL_BASE)
                self.assertLessEqual(off + size, len(d))
                self.assertEqual(off % 32, 0)
            for tag in bg.bitmap_ids(blob):
                self.assertIn(tag, have, f"entry {r['catalog']}: bitmap {tag:#x}")
            if r["anim_count"]:
                self.assertEqual(d[r["anim_off"]:r["anim_off"] + 4], b"DCAP")
                keys = {}
                for i in range(r["anim_count"]):
                    key, off, size = struct.unpack_from("<III", d, r["anim_off"] + 8 + i * 12)
                    keys[key] = (off, size)
                    self.assertLessEqual(off + size, len(d))
                self.assertIn(r["model_tag"], keys)   # the rig row is keyed by the model's local tag
                rig_off, _ = keys[r["model_tag"]]
                self.assertEqual(d[rig_off:rig_off + 4], b"DCAR")
                antr = struct.unpack_from("<I", d, rig_off + 4)[0]
                self.assertIn(0x80000000 | antr, keys)   # and the graph by the renumbered antr

    def test_elite_carries_its_colours_and_tinted_maps(self):
        d = self.disc1
        elite = next(r for r in self.rows() if r["var_count"])
        self.assertEqual(elite["var_count"], 2)   # the minor (blue) and the major (red) of a10
        names = []
        for i in range(elite["var_count"]):
            name, *rgb = bg.VAR.unpack_from(d, elite["var_off"] + i * bg.VAR.size)
            names.append(name.rstrip(b"\0").decode())
            self.assertNotEqual(rgb[:3], [255, 255, 255])   # change colour 0 is the armour
        self.assertEqual(names, ["ELITE MINOR", "ELITE MAJOR"])
        copies = [bg.TEX.unpack_from(d, elite["tex_off"] + i * 32) for i in range(elite["tex_count"])]
        copies = [c for c in copies if c[9] >= 0xC0]
        self.assertEqual({c[9] for c in copies}, {0xC0, 0xC1})   # a tinted copy of each armour base map per variant
        bases = {c[0] for c in copies}
        self.assertTrue(bases)
        self.assertEqual(len(copies), 2 * len(bases))
        report = next(r for r in self.report if r["label"] == "ELITE")
        self.assertEqual(report["variants"], names)
        marine = [r for r in self.rows() if not r["var_count"]]
        self.assertTrue(marine)   # the Chief and Cortana have none

    def test_every_cube_shader_has_its_reflection_pass(self):
        """The viewer reflects every soso with a cube map (OpenCE does; the game only the Chief, vehicles and enemy sheen): the pistol has env rows, the elite
        keeps its sheen records (level 4) beside its own."""
        d = self.disc1
        pistol = next(r for r in self.rows() if r["catalog"] == 35)
        blob = d[pistol["model_off"]:pistol["model_off"] + pistol["model_size"]]
        env_off, env_count = bg.sections(blob)[4:6]
        self.assertGreaterEqual(env_count, 2)
        rows = [er.ENV_ENTRY.unpack_from(blob, env_off + k * er.ENV_ENTRY.size) for k in range(env_count)]
        levels = [r[-1] & 255 for r in rows if r[1] & 1]   # eligible rows: ext bits 0..7 = the lowest quality level
        self.assertTrue(any(lv == 3 for lv in levels), levels)   # ENV_LEVEL_FULL rows
        elite = next(r for r in self.rows() if r["catalog"] == 12)
        eblob = d[elite["model_off"]:elite["model_off"] + elite["model_size"]]
        eo, ec = bg.sections(eblob)[4:6]
        elevels = [r[-1] & 255 for r in (er.ENV_ENTRY.unpack_from(eblob, eo + k * er.ENV_ENTRY.size) for k in range(ec)) if r[1] & 1]
        self.assertTrue(any(lv == 4 for lv in elevels), elevels)   # ENV_LEVEL_SHEEN stays an enemy's sheen

    def test_the_plasma_rifle_gauge_is_an_additive_meter(self):
        """A shader_transparent_meter is a gauge OpenCE draws empty at rest; the viewer pak carries it as an additive map flagged SHADER_METER (convert_models.py,
        level.c gallery_meter_tint breathes it)."""
        d = self.disc1
        rifle = next(r for r in self.rows() if r["catalog"] == 41)
        blob = d[rifle["model_off"]:rifle["model_off"] + rifle["model_size"]]
        sh_off, sh_n = bg.sections(blob)[:2]
        meters = [struct.unpack_from("<IHHII", blob, sh_off + k * 16) for k in range(sh_n)]
        meters = [m for m in meters if m[4] & 32]
        self.assertTrue(meters)
        for tag, perm, kind, base, flags in meters:
            self.assertEqual(kind, 2)             # additive
            self.assertNotEqual(base, 0xFFFFFFFF)  # with its gauge bitmap

    def test_cortana_takes_her_512_map(self):
        cortana = next(r for r in self.report if r["label"] == "CORTANA")
        self.assertTrue(any(m["side"] == 512 for m in cortana["maps"]), cortana["maps"])
        self.assertTrue(cortana["animations"])


class StagingTests(unittest.TestCase):
    def test_stager_switch(self):
        src = (ROOT / "tools/assets/build_map.py").read_text(encoding="utf-8")
        src = src[src.index("def stage_a10_disc("):src.index("def main(")]
        self.assertIn('os.environ.get("DISC_GALLERY")', src)
        self.assertIn('copy(gallery_pak, DISC / "gallery.pak")', src)
        self.assertNotIn("gallery.pak", "".join(p.name for p in (ROOT / "assets_build" / "menu").glob("*")) if (ROOT / "assets_build" / "menu").is_dir() else "")


if __name__ == "__main__":
    unittest.main()
