"""Owner/lead-approved Stage C: separate hips/bob channel, chest unchanged."""
import hashlib
import sys
import struct
import unittest
import numpy as np
from test_depth_cues import ROOT, LEVEL, function, build_and_run
sys.path.insert(0, str(ROOT / "tools/assets"))
import body_weights as bw
import custom_models as cm
import apply_preferred_models as ap


class Runtime(unittest.TestCase):
    def test_springs_limits_pause_chest_bytes_and_sparse_parser(self):
        self.assertIn("body_motion_test: ok",build_and_run("body_motion_test.c",[]))

    def test_all_passes_and_cull_share_displacement(self):
        draw = function("draw_part")
        self.assertLess(draw.index("body_part_vertices(m, part, src, vertex_count);"), draw.index("dyn_part_vertices(m, src"))
        self.assertLess(draw.index("body_part_vertices(m, part, src, vertex_count);"), draw.index("env_vertices(m, src"))
        self.assertIn("if (detail_mode) body_part_vertices",draw)
        self.assertIn("draw_ctx.jig_on || draw_ctx.body_on",function("pose_cull_setup"))
        self.assertNotIn("body_part_vertices",function("ws_part"))


class Weights(unittest.TestCase):
    def test_unknown_mesh_has_no_hair_weights(self):
        p=np.array([[0,0,.16],[0,.01,.16],[0,0,.18]])
        w=bw.weights(p,np.full(3,12),np.array([[0,1,2]]))
        self.assertFalse(w.any())

    def test_real_tiers_clearance_and_no_face_or_leg_paint(self):
        path=ROOT / "export/h2/cortana/preview.npz"
        if not path.exists(): self.skipTest("Cortana reference unavailable")
        data=np.load(path)
        for tier in ("h2","balanced","performance"):
            p=data[tier+"_pos"]; n=data[tier+"_n0"]
            tri=data["h2_tris" if tier=="h2" else tier+"_tris"]
            w=bw.weights(p,n,tri); island=bw.hair_island(p,n,tri)
            hips=(w>0)&(w<128); hair=w>128
            self.assertTrue(hips.any() and hair.any(),tier)
            self.assertTrue((hips & (n == 0)).any(), tier)
            self.assertTrue((n[hips & (n == 0)] == 0).all())
            self.assertTrue(island[hair].all())
            legs=(n==1)|(n==2)
            self.assertTrue(w[legs].any(),tier)
            self.assertFalse(w[legs & (p[:,2] < bw.LOWER_Z_LO)].any(),tier)
            self.assertFalse(w[legs & (p[:,0] > -0.006)].any(),tier)
            self.assertLess(int(w[legs].max()), 70, tier)
            self.assertFalse(w[island & (p[:,2]>.163)].any(),"crown/roots fixed")
            face=p[tri[(~island[tri]).all(1)&(p[tri,2].max(1)>.145)]]
            for i in np.flatnonzero(hair):
                step=np.linspace(0,bw.HAIR_LIMIT,33)
                q=p[i]+np.c_[np.zeros(33),np.sign(p[i,1])*step,np.zeros(33)]
                distance=bw.mesh_distance(q,face)
                self.assertGreaterEqual(distance.min(),distance[0]*.998,tier)
                self.assertGreaterEqual(distance[0],bw.FACE_CLEARANCE,tier)

    def test_sparse_channel_keeps_original_vertices_indices_and_chest_bytes(self):
        path=ROOT / "assets_build/a10/models.pak"
        package=ROOT / "import/prefer/characters/cortana/cortana.dcactor"
        if not path.exists() or not package.exists(): self.skipTest("Cortana inputs unavailable")
        donor=dict(cm.read_models(path.read_bytes()))[390]
        pkg=cm.read_package(package); groups=cm.parse_obj_materials(pkg["obj"])
        skin=cm.read_skin(pkg["files"]["skin.json"].decode(),donor)
        kwargs=dict(skin=skin,tiers=ap.package_tiers(pkg,donor),jiggle=True)
        before,_=cm.build_blob(donor,groups,pkg["meta"]["materials"],{"cortana":1},**kwargs)
        after,stats=cm.build_blob(donor,groups,pkg["meta"]["materials"],{"cortana":1},body_motion=True,**kwargs)
        aoff=struct.unpack_from("<9I",before,36); boff=struct.unpack_from("<9I",after,36)
        nv,ni=struct.unpack_from("<2I",before,20)
        self.assertEqual(before[aoff[7]:aoff[7]+nv*24],after[boff[7]:boff[7]+nv*24])
        self.assertEqual(before[aoff[8]:aoff[8]+ni*2],after[boff[8]:boff[8]+ni*2])
        count=struct.unpack_from("<H",after,16)[0]
        moving=0
        for part in range(count):
            off=boff[6]+40*part
            flags=struct.unpack_from("<H",after,off+2)[0]
            if not flags & bw.PART_BODY_MOTION: continue
            dataoff=struct.unpack_from("<I",after,off+36)[0]
            self.assertEqual(dataoff%2,0)
            n=struct.unpack_from("<H",after,dataoff)[0];moving+=n
            ids=np.frombuffer(after,"<u2",n,dataoff+2)
            self.assertTrue((np.diff(ids.astype(int))>0).all())
            self.assertTrue(np.frombuffer(after,"u1",n,dataoff+2+n*2).any())
        self.assertLess(stats["body_motion_bytes"],1000)
        self.assertGreater(moving,30)
        self.assertIn("+body"+str(bw.VERSION),ap.signature(package,"explicit",True))


class FloodSoft(unittest.TestCase):
    """Lead spec F1: the infection form's sac and the carrier's sacks, deterministic by bone, never the tentacles or the tail."""

    @staticmethod
    def strip():
        """A row of 6 quads along x: vertices 0..13, bottom row y 0, top row y 1; columns 0..2 skinned to 'sac', 3..6 to 'body'."""
        import convert_models as conv
        v = np.zeros(14, conv.VOUT)
        for i in range(7):
            for j in range(2):
                k = i * 2 + j
                v["p"][k] = (i * 0.01, j * 0.01, 0.1)
                v["n0"][k] = 1 if i <= 2 else 0
                v["n1"][k] = 255
                v["w"][k] = 32767
        tris = []
        for i in range(6):
            a, b, c, d = i * 2, i * 2 + 1, i * 2 + 2, i * 2 + 3
            tris += [a, b, c, b, d, c]
        return v, np.array(tris)

    def test_groups_by_bone_name_fail_closed(self):
        path = "characters\\flood_infection\\flood_infection"
        self.assertEqual(bw.soft_groups(path, ["frame body-base", "frame body-sac"]), [(1, (1,))])
        self.assertEqual(bw.soft_groups(path, ["frame body-base"]), [])   # unknown skeleton: nothing moves
        self.assertEqual(bw.soft_groups("characters\\marine\\marine", ["frame body-sac"]), [])
        carrier = ["frame sack root", "frame sack center", "frame sack left", "frame sack right"]
        self.assertEqual(bw.soft_groups("characters\\floodcarrier\\floodcarrier", carrier), [(0, (0, 1)), (2, (2,)), (3, (3,))])
        self.assertLessEqual(max(len(s["groups"]) for s in bw.SOFT_MODELS.values()), 3)   # max 3 scalar groups per placement
        for spec in bw.SOFT_MODELS.values():
            for group in spec["groups"]:
                for name in group:
                    self.assertNotRegex(name, "tentacle|tail|antenna|arm|leg|thigh|knee|foot|head")

    def test_mask_sac_only_faded_over_the_join(self):
        v, tris = self.strip()
        path = "characters\\flood_infection\\flood_infection"
        names = ["frame body-base", "frame body-sac"]
        w = bw.soft_weights(path, names, "characters\\flood_infection\\shaders\\flood_infection", v, tris)
        self.assertFalse(w[v["n0"] == 0].any())                                   # the body never moves
        self.assertTrue(((w[w > 0] >> bw.SOFT_GROUP_SHIFT) == 0).all())           # one group
        self.assertEqual(int(w[0] & 63), bw.SOFT_WEIGHT_MAX)                      # 2 rings in: full
        self.assertEqual(int(w[4] & 63), 32)                                      # one ring from the body: half (the blend across the join)
        self.assertFalse(w[6:].any())                                             # the body's own column and beyond: still
        self.assertGreaterEqual(int(w[2] & 63), int(w[4] & 63) + 1)               # falling toward the join
        tentacles = bw.soft_weights(path, names, "characters\\flood_infection\\shaders\\infection_tentacles", v, tris)
        self.assertFalse(tentacles.any())                                         # the tentacle part: no channel
        packet = bw.soft_channel(w)
        n = struct.unpack_from("<H", packet)[0]
        self.assertEqual(n, int((w > 0).sum()))
        self.assertEqual(len(packet) % 2, 0)
        self.assertEqual(bw.soft_channel(np.zeros(5, np.uint8)), b"")

    def test_converter_leaves_every_vertex_byte(self):
        """The real models (needs the Xbox image): vertices, indices, the pad byte equal with and without the channel; anchors in the node pad."""
        import convert_models as conv
        import halotags as ht
        if not ht.config().get("HALO_XISO"):
            self.skipTest("HALO_XISO not set")
        for mp, path, groups in (("c10", "characters\\flood_infection\\flood_infection", 1), ("c20", "characters\\floodcarrier\\floodcarrier", 3)):
            m = ht.load_map(mp)
            tag = next(t for t in m.tags if t.path == path and t.cls in ("mod2", "mode"))
            on, stats, _ = conv.convert(m, tag)
            saved = dict(bw.SOFT_MODELS)
            bw.SOFT_MODELS.clear()
            try:
                off, _, _ = conv.convert(m, tag)
            finally:
                bw.SOFT_MODELS.update(saved)
            o = struct.unpack_from("<9I", on, 36)
            self.assertEqual(o, struct.unpack_from("<9I", off, 36))
            nv, ni = struct.unpack_from("<2I", on, 20)
            self.assertEqual(on[o[7]:o[7] + 24 * nv], off[o[7]:o[7] + 24 * nv])
            self.assertEqual(on[o[8]:o[8] + 2 * ni], off[o[8]:o[8] + 2 * ni])
            nodes, parts = struct.unpack_from("<H", on, 4)[0], struct.unpack_from("<H", on, 16)[0]
            pads = sorted(struct.unpack_from("<h", on, o[0] + 44 * k + 6)[0] for k in range(nodes))
            self.assertEqual([p for p in pads if p], list(range(1, groups + 1)))
            soft_parts = 0
            for k in range(parts):
                a, b = on[o[6] + 40 * k:o[6] + 40 * k + 40], off[o[6] + 40 * k:o[6] + 40 * k + 40]
                self.assertEqual((a[:2], a[4:36]), (b[:2], b[4:36]))
                if struct.unpack_from("<H", a, 2)[0] & bw.PART_BODY_SOFT:
                    soft_parts += 1
                    at = struct.unpack_from("<I", a, 36)[0]
                    count = struct.unpack_from("<H", on, at)[0]
                    w = np.frombuffer(on, "u1", count, at + 2 + 2 * count)
                    self.assertTrue(((w >> 6) < groups).all() and (w & 63).all())
            self.assertGreater(soft_parts, 0)
            self.assertEqual(stats["soft_groups"]["groups"], groups)
            self.assertLess(len(on) - len(off), 1024)   # under a KB per model


class FloodWiring(unittest.TestCase):
    def test_schedule_range_and_passes(self):
        draw = function("draw_models")
        self.assertIn("placement_order[j].d >= BODY_SOFT_RANGE*BODY_SOFT_RANGE", draw)   # 8 wu
        self.assertIn("soft_cand[soft_cand_n++].d = placement_order[j].d;", draw)        # the opaque pass's nearest
        self.assertIn("jig_schedule(jig_keys,jig_count);", draw)                          # one schedule a frame, the shared four
        prep = function("soft_prepare")
        self.assertIn("pl->corpse", prep)                                                 # bodies never
        self.assertIn("jig_budget.slot[slot_id].mix", prep)                               # the 0.3 s handover fade
        self.assertIn("BODY_SOFT_RANGE - shz_sqrtf(dist2)", prep)                         # the last wu fade
        self.assertNotIn("chest_age", prep)                                               # fixed tuning, never AGE
        self.assertIn("draw_ctx.body_soft_on", function("pose_cull_setup"))
        self.assertNotIn("body_part_vertices", function("ws_part"))                       # shadows use the unmoved mesh
        self.assertIn("if (part_flags & PART_BODY_SOFT)", function("body_part_vertices"))
        self.assertIn("soft_model_flags(m);", LEVEL)
        self.assertEqual(bw.PART_BODY_SOFT, 0x1000)


class FloodGrowth(unittest.TestCase):
    """F2 (her pick: option 2): the combat forms' growth by the skin's growth colour AND protrusion, per-actor random on top."""

    def test_growth_colour(self):
        tex = np.zeros((8, 32, 3), np.uint8)
        for i, rgb in enumerate(((225, 210, 160), (70, 92, 50), (110, 125, 140), (125, 72, 30))):   # cream growth, camo, Elite skin, fibres
            tex[:, i * 8:(i + 1) * 8] = rgb
        uv = np.array([[(i * 8 + 4) / 32.0, 0.5] for i in range(4)])
        c = bw.growth_colour(tex, uv)
        self.assertGreater(c[0], 0.9)
        self.assertTrue((c[1:] < 0.05).all(), c)

    def test_bump_is_relative_to_the_body(self):
        """A lump on a curved body scores; the body's own curvature does not."""
        import convert_models as conv
        n = 9
        xs = np.linspace(-1, 1, n)
        pos, nrm = [], []
        for y in xs:
            for x in xs:
                z = 0.3 * (1 - x * x)   # a convex bend (a shoulder)
                pos.append((x, y, z + (0.12 if (x, y) == (0.0, 0.0) else 0.0)))   # and a lump in the middle
                nrm.append((0, 0, 1))
        tris = []
        for j in range(n - 1):
            for i in range(n - 1):
                a = j * n + i
                tris += [a, a + 1, a + n, a + 1, a + n + 1, a + n]
        p = np.asarray(pos)
        key, adj, boundary = bw.welded(p, np.array(tris))
        b = bw.growth_bump(p, np.asarray(nrm, float), key, adj)
        centre = (n // 2) * n + n // 2
        self.assertGreater(b[centre], 0.9)
        interior = [j * n + i for j in range(2, n - 2) for i in range(2, n - 2) if j * n + i != centre and abs(i - n // 2) + abs(j - n // 2) > 2]
        self.assertLess(float(b[interior].max()), 0.2)
        self.assertEqual(len(boundary), 4 * (n - 1))   # the open edge ring: the joins never move
        del conv

    def test_real_masks(self):
        """The real combat forms (needs the Xbox image): only the torso bones' vertices move; the vertex bytes are unchanged; the anchors carry the roll bit."""
        import convert_models as conv
        import halotags as ht
        if not ht.config().get("HALO_XISO"):
            self.skipTest("HALO_XISO not set")
        m = ht.load_map("c20")
        for path in ("characters\\floodcombat_human\\floodcombat_human", "characters\\floodcombat elite\\floodcombat elite"):
            tag = next(t for t in m.tags if t.path == path and t.cls in ("mod2", "mode"))
            names = [nd["name"] for nd in tag.node["nodes"]]
            torso = {names.index(x) for x in ("bip01 spine", "bip01 spine1", "bip01 l clavicle", "bip01 r clavicle")}
            on, stats, _ = conv.convert(m, tag)
            saved = dict(bw.SOFT_MODELS)
            bw.SOFT_MODELS.clear()
            try:
                off, _, _ = conv.convert(m, tag)
            finally:
                bw.SOFT_MODELS.update(saved)
            o = struct.unpack_from("<9I", on, 36)
            nv, ni = struct.unpack_from("<2I", on, 20)
            self.assertEqual(on[o[7]:o[7] + 24 * nv], off[o[7]:o[7] + 24 * nv])
            self.assertEqual(on[o[8]:o[8] + 2 * ni], off[o[8]:o[8] + 2 * ni])
            nodes, parts = struct.unpack_from("<H", on, 4)[0], struct.unpack_from("<H", on, 16)[0]
            pads = sorted(p for p in (struct.unpack_from("<h", on, o[0] + 44 * k + 6)[0] for k in range(nodes)) if p)
            self.assertEqual(pads, [bw.SOFT_RANDOM | 1, bw.SOFT_RANDOM | 2, bw.SOFT_RANDOM | 3])
            moving = 0
            for k in range(parts):
                rec = on[o[6] + 40 * k:o[6] + 40 * k + 40]
                if not struct.unpack_from("<H", rec, 2)[0] & bw.PART_BODY_SOFT:
                    continue
                fv = struct.unpack_from("<I", rec, 4)[0]
                at = struct.unpack_from("<I", rec, 36)[0]
                count = struct.unpack_from("<H", on, at)[0]
                idx = np.frombuffer(on, "<u2", count, at + 2)
                n0 = [on[o[7] + 24 * (fv + int(i)) + 20] for i in idx]
                self.assertTrue(set(n0) <= torso, path)   # never the head, arms, legs, antennas or spikes
                moving += count
            self.assertGreater(moving, 40)
            self.assertEqual(stats["soft_groups"]["version"], bw.SOFT_VERSION)

    def test_wiring(self):
        pick = function("soft_pick_of")
        self.assertIn("gameplay.actors[pl->actor].id", pick)   # the spawn row: the same roll after a save reload
        self.assertIn("body_soft_pick(", pick)
        self.assertNotIn("rand(", pick)
        self.assertIn("if (!m->soft_random) return 1;", pick)   # the infection form and the carrier always move (F1)
        self.assertIn("!soft_pick_of(pm, p, placement_order[j].i, &strength)", function("draw_models"))   # rolled off: no slot
        prep = function("soft_prepare")
        self.assertIn("* strength", prep)
        self.assertIn("BODY_SOFT_RANGE", prep)   # the 8 wu cap is unchanged
        self.assertIn("#define BODY_PLACEMENTS 4", (ROOT / "src/body_motion.h").read_text(encoding="utf-8"))
        self.assertLess(LEVEL.index("static int soft_pick_of("), LEVEL.index("#if CORTANA_JIGGLE\n#define JIG_POOL 4"))   # used by draw_models even when the kill switch is 0
