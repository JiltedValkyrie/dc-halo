"""Every machine whose OpenCE tag has a collision model gets a collider (her boot, c10 interiorb: she WALKED THROUGH the energy bridge of control 19).

OpenCE collides every machine through its coll tag, the nodes posed by the device animation (objects collision_model, bipeds.c biped_fix_position). The port's name rules (a `\doors\` folder,
"door" / "lift" / "elevator" in the tag name, the map module's COLLIDING_MACHINES) left out the c10 energy bridge (4 + 1 fast placements), c20's platforms and d40's engine pistons, louvres and
lights. convert_campaign.machine_tag_collides now reads the tag: a machine with a model and a collision model collides, except in a10 and the Alpha maps (frozen packages), cinematic
effects, and the map module's NOT_COLLIDING_MACHINES (c20's door_mainshaft, a Dreamcast departure). The bridge's deck slabs slide together with the device position: solid only extended."""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

B = chr(92)


def P(*parts):
    return B.join(parts)


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
CC = shutil.which(os.environ.get("CC", "gcc"))
MAPS = ("a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40")


class Audit(unittest.TestCase):
    def test_every_machine_with_a_collision_model_has_a_collider(self):
        import convert_campaign as cc
        import campaign_maps
        import halotags as ht
        built = tuple(name for name in MAPS if (ROOT / "assets_build" / name / "tags.pak").exists())
        if os.environ.get("HALO_TESTS_REQUIRE_ASSETS") and len(built) != len(MAPS):
            self.fail("machine collision audit: maps not built: " + ", ".join(sorted(set(MAPS) - set(built))))
        if len(built) != len(MAPS):
            print("LOUD SKIP test_machine_collision: audit covers %d of %d maps" % (len(built), len(MAPS)), file=sys.stderr)
        if not built:
            self.skipTest("no campaign tags.pak built for the machine collision audit")
        gaps = {}
        for name in built:
            pack = cc.Pack(ROOT / "assets_build" / name)
            scn = next(pack.node(i) for i, t in pack.tags.items() if t.cls == "scnr")
            module = campaign_maps.load(name)
            for entry in scn["machine palette"]:
                mach = pack.dep(entry, "name")
                if mach == cc.NONE:
                    continue
                node = pack.node(mach)
                has = pack.dep(node, "collision model") != cc.NONE and pack.dep(node, "model") != cc.NONE
                collides = cc.machine_tag_collides(pack, module, mach)
                path = pack.tags[mach].path
                if has and not collides:
                    gaps.setdefault(name, set()).add(path.lower())
        # what is left out on purpose: effects of the cinematics (a light, a flash) and the module's own departure list
        expected = {"b30": {P("cinematics", "effects", "lights", "shaft open lens", "shaft open lens")}, "c20": {P("levels", "c20", "devices", "door_mainshaft", "door_mainshaft")}}
        # A partial bake still gets the exact gap census for every map it contains.
        self.assertEqual({name: paths for name, paths in expected.items() if name in built}, gaps)

    def test_the_machines_the_report_names(self):
        import convert_campaign as cc
        import campaign_maps
        if not (ROOT / "assets_build/c10/tags.pak").exists():
            self.skipTest("c10 not built")
        pack = cc.Pack(ROOT / "assets_build/c10")
        scn = next(pack.node(i) for i, t in pack.tags.items() if t.cls == "scnr")
        module = campaign_maps.load("c10")
        found = {pack.tags[pack.dep(e, "name")].path.lower(): cc.machine_tag_collides(pack, module, pack.dep(e, "name")) for e in scn["machine palette"] if pack.dep(e, "name") != cc.NONE}
        self.assertTrue(found[P("levels", "c10", "devices", "bridge", "bridge")])
        self.assertTrue(found[P("levels", "c10", "devices", "bridge", "bridge fast")])
        self.assertTrue(found[P("levels", "c10", "devices", "lift", "lift")])
        self.assertFalse(found[P("cinematics", "effects", "teleportation", "teleportation short")])

    def test_a10_and_the_alpha_maps_are_unchanged(self):
        import convert_campaign as cc
        import halotags as ht
        if not (ROOT / "assets_build/a10/tags.pak").exists():
            self.skipTest("a10 not built")
        pack = cc.Pack(ROOT / "assets_build/a10")
        scn = next(pack.node(i) for i, t in pack.tags.items() if t.cls == "scnr")
        for entry in scn["machine palette"]:
            mach = pack.dep(entry, "name")
            if mach != cc.NONE:
                self.assertEqual(cc.machine_collides(None, pack.tags[mach].path), cc.machine_tag_collides(pack, None, mach), pack.tags[mach].path)
                import campaign_maps
                self.assertEqual(cc.machine_collides(campaign_maps.load("a10"), pack.tags[mach].path), cc.machine_tag_collides(pack, campaign_maps.load("a10"), mach), pack.tags[mach].path)


@unittest.skipUnless(CC and (ROOT / "assets_build/c10/campaign/doorcoll.pak").exists(), "host gcc or the c10 bake missing")
class BridgeHost(unittest.TestCase):
    def test_the_energy_bridge_is_solid_only_extended(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "mb.exe"
            subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-Dmemalign(a,n)=malloc(n)", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/machine_bridge_test.c"), str(ROOT / "src/devices.c"), str(ROOT / "src/collision.c"), str(ROOT / "src/anim.c"),
                            str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"), "-lm", "-o", str(exe)], check=True)
            root = ROOT / "assets_build/c10"
            run = subprocess.run([str(exe), str(root / "models.pak"), str(root / "anims.pak"), str(root / "campaign/doorcoll.pak"), "1483", "1"], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        gaps = [float(g) for g in re.findall(r"widest gap along the span: ([0-9.]+) wu", run.stdout)]
        self.assertEqual(len(gaps), 3, run.stdout)
        self.assertGreater(gaps[0], 8.0, run.stdout)    # retracted: the middle of the span is open (a body falls)
        self.assertGreater(gaps[1], 2.0, run.stdout)    # half way: still open
        self.assertLess(gaps[2], 0.2, run.stdout)       # extended: the four slabs close the span (a body walks across)
        self.assertIn("top z 1.94..1.94", run.stdout)   # one deck height at every position


if __name__ == "__main__":
    unittest.main()
