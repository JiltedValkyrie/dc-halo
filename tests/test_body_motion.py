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
