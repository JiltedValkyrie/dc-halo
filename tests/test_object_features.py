"""K2 stage 6: placed scenery as FEATURES of OpenCE's collision_move_pill (docs/PERF_NOTES.md "K2-C2").

  * tools/assets/convert_object_collision.py build_feature_pak / read_feature_pak (objfeat.pak 'DCOF'), collision_parts.node_parts features=
  * tests/objfeat_test.c: the objects' features (objcoll_gather's matrices, bipmove.c append_part) against an independent polygon oracle, over every built map with an objfeat.pak
  * level.c glue (source checks: the host cannot link level.c): the props are no post clip any more, the lip step is gone, the mover is declined without objfeat.pak
"""
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import collision_parts as cparts  # noqa: E402
import convert_object_collision as coc  # noqa: E402

LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")
MOVER = (ROOT / "src/actor_mover.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")
MOVER_H = (ROOT / "src/actor_mover.h").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")
MAPS = ("a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40")


def compiler():
    cc = shutil.which(os.environ.get("CC", "gcc"))
    if not cc and os.name == "nt" and Path("C:/msys64/mingw64/bin/gcc.exe").exists():
        cc = "C:/msys64/mingw64/bin/gcc.exe"
    if not cc:
        raise unittest.SkipTest("host C compiler missing")
    return cc


def function(src, signature):
    start = src.index(signature)
    end = src.index("\n}\n", start)
    return src[start:end]


class FeaturePakTests(unittest.TestCase):
    def models(self):
        part = lambda tag: ([[1.0, 0, 0, 0], [0, 1.0, 0, 0], [0, 0, 1.0, 0]], b"DCCB" + bytes(28), b"DCMF" + bytes([tag]) * 5)
        return [(7, [part(1), part(2)], [0, 0, 0], [1, 1, 1]), (3, [part(3)], [0, 0, 0], [1, 1, 1]), (9, [], None, None)]

    def test_pak_round_trip_in_objcoll_part_order(self):
        feat = coc.read_feature_pak(coc.build_feature_pak(self.models()))
        self.assertEqual([f[:4] for f in feat], [b"DCMF"] * 3)
        self.assertEqual([f[4] for f in feat], [3, 1, 2])   # models sorted by tag like build_pak: tag 3 (one part), tag 7 (two); a model without parts is left out
        pak = coc.build_pak([(m[0], [p[:2] for p in m[1]], m[2], m[3]) for m in self.models()])
        self.assertEqual(len(coc.read_pak(pak)), 2)
        self.assertEqual(sum(len(m[3]) for m in coc.read_pak(pak)), len(feat))

    def test_build_pak_ignores_the_feature_item(self):
        with_dcm = coc.build_pak(self.models())
        without = coc.build_pak([(m[0], [p[:2] for p in m[1]], m[2], m[3]) for m in self.models()])
        self.assertEqual(with_dcm, without)   # objcoll.pak is byte for byte what it was before objfeat.pak existed

    def test_blobs_are_four_byte_aligned_and_checked(self):
        data = coc.build_feature_pak(self.models())
        for i in range(3):
            offset, size = struct.unpack_from("<II", data, 16 + 8 * i)
            self.assertEqual(offset % 4, 0)
        with self.assertRaises(ValueError):
            coc.read_feature_pak(b"XXXX" + data[4:])
        with self.assertRaises(ValueError):
            coc.read_feature_pak(data[:-8])

    def test_node_parts_carries_the_features_only_when_asked(self):
        import test_object_collision_convert as t
        raw, nodes = t.coll_tag([(0, [2]), (1, [3])])
        world = cparts.node_world(t.dcmd([(0, 0, 0)] * 2))
        plain = cparts.node_parts(raw, nodes, world)
        self.assertEqual([len(p) for p in plain], [4, 4])
        seen = []
        rich = cparts.node_parts(raw, nodes, world, features=lambda r, off: seen.append(off) or b"DCMF")
        self.assertEqual([len(p) for p in rich], [5, 5])
        self.assertEqual(seen, [n["bsps"][0].off for n in nodes])
        self.assertEqual([p[:4] for p in plain], [p[:4] for p in rich])


class BuiltMapTests(unittest.TestCase):
    def test_every_built_objcoll_pak_has_its_objfeat_pak(self):
        checked = 0
        for name in MAPS:
            campaign = ROOT / "assets_build" / name / "campaign"
            if not (campaign / "objcoll.pak").exists():
                continue
            self.assertTrue((campaign / "objfeat.pak").exists(), f"{name}: objcoll.pak without objfeat.pak (rebuild: convert_object_collision.py)")
            feat = coc.read_feature_pak((campaign / "objfeat.pak").read_bytes())
            parts = sum(len(m[3]) for m in coc.read_pak((campaign / "objcoll.pak").read_bytes()))
            self.assertEqual(len(feat), parts, name)
            checked += 1
        if not checked:
            self.skipTest("no built map with objcoll.pak")

    def test_size_budget(self):
        """The part features are a few tens of KB a map (docs/PERF_NOTES.md K2-C2): the DCCB trees stay for rays, projectiles and sight."""
        sizes = {}
        for name in MAPS:
            path = ROOT / "assets_build" / name / "campaign" / "objfeat.pak"
            if path.exists():
                sizes[name] = path.stat().st_size
        if not sizes:
            self.skipTest("no built objfeat.pak")
        for name, size in sizes.items():
            self.assertLess(size, 64 * 1024, name)


class DifferentialTests(unittest.TestCase):
    """tests/objfeat_test.c over every built map: >1,000,000 random pill points against the polygon oracle."""

    @classmethod
    def setUpClass(cls):
        cc = compiler()
        cls.tmp = tempfile.TemporaryDirectory()
        cls.exe = Path(cls.tmp.name) / ("objfeat_test.exe" if os.name == "nt" else "objfeat_test")
        cls.env = dict(os.environ, PATH=str(Path(cc).parent) + os.pathsep + os.environ.get("PATH", ""))
        subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Isrc", "-Ithird_party/SH4DER-PVR/third_party/sh4zam/include", "-Dmemalign(a,n)=malloc(n)", "tests/objfeat_test.c",
                        "src/objcoll.c", "src/bipmove.c", "src/collision.c", "-lm", "-o", str(cls.exe)], cwd=ROOT, env=cls.env, check=True)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def test_features_match_the_oracle(self):
        ran = 0
        for name in MAPS:
            campaign = ROOT / "assets_build" / name / "campaign"
            bsp = sorted((ROOT / "assets_build" / name / "bsp").glob("*.dcc"))
            if not (campaign / "objfeat.pak").exists() or not bsp or not bsp[0].with_suffix(".dcm").exists():
                continue
            run = subprocess.run([str(self.exe), str(campaign / "objcoll.pak"), str(campaign / "objfeat.pak"), str(bsp[0]), str(bsp[0].with_suffix(".dcm")), "2500"],
                                 cwd=ROOT, env=self.env, capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, name + "\n" + run.stdout + run.stderr)
            self.assertIn("failed 0", run.stdout, name)
            samples = int(re.search(r"samples (\d+)", run.stdout).group(1))
            inside = int(re.search(r"agree_inside (\d+)", run.stdout).group(1))
            self.assertGreaterEqual(samples, 50000, name)   # 2500 samples a model: c20 has exactly 20 feature models, 50,000 (the floor is 20 models' worth, not one sample more)
            self.assertGreater(inside, samples // 50, name)   # not vacuous: a share of the samples are inside a feature
            ran += 1
        if not ran:
            self.skipTest("no built map with objfeat.pak")


class GlueTests(unittest.TestCase):
    def test_props_are_no_post_clip_any_more(self):
        self.assertNotIn("objcoll_trace", function(LEVEL, "static float player_clip("))
        self.assertNotIn("objcoll_trace", function(LEVEL, "static float bip_world_clip("))
        self.assertNotIn("is_prop", LEVEL)
        self.assertNotIn("AMOVE_PROP_LIP", MOVER + MOVER_H)
        self.assertNotIn("lip_step", MOVER + MOVER_H + LEVEL)

    def test_the_mover_is_declined_without_the_scenery_features(self):
        self.assertIn("objcoll_part_count() && !objcoll_features_loaded()", LEVEL)
        decline = LEVEL.index("objcoll_part_count() && !objcoll_features_loaded()")
        self.assertLess(decline, LEVEL.index("load_mover(path);", decline))
        campaign = LEVEL[LEVEL.index('objcoll_load(map_file("campaign/objcoll.pak"))') - 40:][:400]
        self.assertIn('objcoll_load_features(map_file("campaign/objfeat.pak"))', campaign)

    def test_features_are_registered_with_the_mover_and_dropped_with_the_pak(self):
        src = (ROOT / "src/objcoll.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")
        self.assertIn("bipmove_set_objects(objcoll_gather, NULL);", src)
        self.assertIn("bipmove_set_objects(NULL, NULL);", function(src, "static void features_free(void)"))
        self.assertIn("features_free();", function(src, "void objcoll_free(void)"))

    def test_the_staging_whitelists_carry_objfeat_pak(self):
        text = (ROOT / "tools/assets/build_map.py").read_text(encoding="utf-8")
        for name, part in (("stage_a10_disc", text[text.index("def stage_a10_disc("):text.index("def main(")]), ("stage_map", text[text.index("def stage_map("):text.index("def built(")])):
            self.assertIn('"objcoll.pak", "objfeat.pak"', part, name)

    def test_the_actor_post_clip_is_for_the_machines_only(self):
        clip = function(LEVEL, "static float bip_world_clip(")
        # the post clip is the door / machine panels only, and skips the boxes the mover already carries as features while their device is at rest
        self.assertIn("devices_trace_unfeatured(&devices,a,b,radius,n)", clip)
        self.assertNotIn("devices_trace(&devices", clip)
        self.assertNotIn("objcoll", clip)


if __name__ == "__main__":
    unittest.main()
