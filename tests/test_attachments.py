"""Object attachment emitters (CE fidelity plan B1): tools/assets/export_attachments.py.

Pure cases build tags out of dicts (no map): the DCAT layout against src/fx.c, marker lookup (objects.c object_get_marker_by_name), the effe
particle filters (effects.c effect_allowed_by_environment: space only never emits), point physics numbers (point_physics.c), pctl key times.
Map cases (skipped without HALO_XISO / built assets) run the exporter on a10 and a30 into a temp copy of their inputs."""
import re
import shutil
import struct
import sys
import tempfile
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import export_attachments as ea  # noqa: E402


from tests import invader_defs   # the invader schema: a named skip before the first reader (a KeyError without the definitions)
INVADER = invader_defs.present()
class FakeTag:
    def __init__(self, index, path, node, cls="part"):
        self.index, self.path, self.node, self.cls = index, path, node, cls


class FakeDep:
    def __init__(self, tag, cls=None):
        self.tag, self.cls, self.path = tag, cls or tag.cls, tag.path

    def __bool__(self):
        return True


NULL = None


def pphy(mass=100.0, friction=10.0, gravity=0.1, flags=0):
    return FakeDep(FakeTag(5, "pphy test", {"mass scale": mass, "air friction": friction, "air gravity scale": gravity, "flags": flags}, "pphy"))


def bitmaps_json(tag=7, sprites=2):
    sp = [{"bitmap": i % 2, "left": 0.0, "right": 0.25, "top": 0.0, "bottom": 0.25, "reg": [0.1, 0.1]} for i in range(sprites)]
    return [{"tag": tag, "name": "bitmap test", "sequences": [{"first": 0, "count": 0, "sprites": sp}],
             "data": [{"w": 128, "h": 128}, {"w": 64, "h": 64}]}]


def part_node(flags=1 << 9, blend="add"):
    return {"flags": flags, "bitmap": FakeDep(FakeTag(7, "bitmap test", {}, "bitm")), "physics": pphy(), "lifespan": (1.0, 1.5),
            "fade in time": 0.0, "fade out time": 1.0, "radius animation": (1.0, 2.0), "animation rate": (15.0, 15.0),
            "fade end size": 4.0, "first sequence index": 0, "initial sequence count": 1, "looping sequence count": 0,
            "final sequence count": 0, "sprite size": 1.0 / 32.0, "orientation": "screen facing", "framebuffer blend function": blend,
            "minimum size": 0.0}


def effect_particle(create_in="any environment", create="independent of camera mode", part=None, location=0):
    return {"particle type": FakeDep(part or FakeTag(9, "part test", part_node())), "create in": create_in, "create": create,
            "violence mode": "either mode", "location": location, "relative direction vector": (0.0, 0.0, 1.0), "relative direction": (0.0, 0.0),
            "relative offset": (0.0, 0.0, 0.0), "flags": 2, "distribution function": "constant", "count": (1, 3), "distribution radius": (0.0, 0.1),
            "velocity": (1.0, 2.0), "velocity cone angle": 0.1, "angular velocity": (0.0, 1.0), "radius": (0.5, 0.6),
            "tint lower bound": (1.0, 1.0, 1.0, 1.0), "tint upper bound": (1.0, 1.0, 0.5, 0.5), "a scales values": 0, "b scales values": 0}


def effe(particles, parts=()):
    node = {"flags": 0, "loop start event": -1, "loop stop event": -1, "locations": [{"marker name": "smoker"}],
            "events": [{"skip fraction": 0.0, "delay bounds": (0.0, 0.0), "duration bounds": (0.05, 0.05), "parts": list(parts),
                        "particles": particles}]}
    return FakeDep(FakeTag(11, "effe test", node, "effe"))


@unittest.skipUnless(INVADER, invader_defs.REASON)
class Pure(unittest.TestCase):
    def test_row_sizes_match_fx_c(self):
        """src/fx.c att_row_size (pinned by its _Static_asserts) and the exporter's ROW_SIZE are one table."""
        text = (ROOT / "src" / "fx.c").read_text()
        row = re.search(r"att_row_size\[FX_ATT_SECTIONS\] = \{([^}]*)\}", text).group(1)
        self.assertEqual([int(v) for v in row.split(",")], [ea.ROW_SIZE[s] for s in ea.SECTIONS])
        self.assertIn(f"FX_ATT_VERSION {ea.VERSION}", (ROOT / "src" / "fx.h").read_text())

    def test_x30_scripted_effects_and_their_parts(self):
        """v2: every effe a10's scripts fire (x30's pyro, the space beams, the lifepod launch) is a scripted instance of every BSP, and its
        particle-system parts have their own instances (owner_kind 2 and 3; src/level.c att_effect_start / att_part)."""
        path = ROOT / "assets_build/a10/bsp/a10_space.att"
        if not path.exists():
            self.skipTest("a10 not built")
        t = ea.unpack_dcat(path.read_bytes())
        insts = [struct.unpack_from("<3fI4H4B", r) for r in t["insts"]]
        effects = [struct.unpack_from("<I2B2b6H", r) for r in t["effects"]]
        scripted = {effects[i[5]][0] for i in insts if i[8] == ea.OWNER_SCRIPTED_EFFECT}
        systems = {i[5] for i in insts if i[8] == ea.OWNER_SCRIPTED_PCTL}
        self.assertGreaterEqual(len(scripted), 6)
        parts = [struct.unpack_from("<BBHII", r) for r in t["parts"]]
        pctl = {p[2] for p in parts if p[0] == ea.PART_PCTL}
        self.assertTrue(pctl and pctl <= systems)                          # every particle system a part makes can be started
        self.assertTrue(any(p[0] == ea.PART_SOUND for p in parts))

    def test_pack_unpack(self):
        tables = {s: [bytes([i]) * ea.ROW_SIZE[s] for i in range(2)] for s in ea.SECTIONS}
        tables["funcs"] = []
        blob = ea.pack_dcat(tables)
        self.assertEqual(blob[:4], b"DCAT")
        back = ea.unpack_dcat(blob)
        for s in ea.SECTIONS:
            self.assertEqual(back[s], tables[s])
            off = struct.unpack_from("<I", blob, 8 + 8 * ea.SECTIONS.index(s))[0]
            self.assertEqual(off % 4, 0, s)
        with self.assertRaises(ea.BuildError):
            ea.pack_dcat({**tables, "keys": [b"\0" * 3]})

    def test_markers(self):
        """object_get_marker_by_name: every instance of the name (case-insensitive) on permutation 0; '' = node 0; unknown = None."""
        ident = (0.0, 0.0, 0.0, 1.0)
        node = {"nodes": [{"default rotation": ident, "default translation": (1.0, 0.0, 0.0), "parent node index": -1},
                          {"default rotation": ident, "default translation": (0.0, 2.0, 0.0), "parent node index": 0}],
                "markers": [{"name": "Smoker", "instances": [
                    {"region index": 0, "permutation index": 0, "node index": 1, "translation": (0.0, 0.0, 3.0), "rotation": ident},
                    {"region index": 0, "permutation index": 1, "node index": 1, "translation": (9.0, 9.0, 9.0), "rotation": ident},
                    {"region index": 1, "permutation index": 0, "node index": 0, "translation": (0.0, 0.0, 0.5), "rotation": ident}]}]}
        model = FakeTag(1, "model test", node, "mod2")
        pts = ea.markers(model, "smoker")
        self.assertEqual(len(pts), 2)
        np.testing.assert_allclose(pts[0][:3, 3], (1.0, 2.0, 3.0))
        np.testing.assert_allclose(pts[1][:3, 3], (1.0, 0.0, 0.5))
        np.testing.assert_allclose(ea.markers(model, "")[0][:3, 3], (1.0, 0.0, 0.0))
        self.assertIsNone(ea.markers(model, "fire glow"))

    def test_effect_filters_and_part_row(self):
        packer = ea.Packer(ea.Sheets(bitmaps_json()))
        dep = effe([effect_particle(), effect_particle(create_in="space only"), effect_particle(create_in="water only"),
                    effect_particle(create="only in first person"), effect_particle(part=FakeTag(10, "dies in air", part_node(flags=1 << 8)))],
                   parts=[{"type": FakeDep(FakeTag(12, "damage", {}, "jpt!"))}])
        index, rep = packer.effect(dep)
        self.assertEqual(index, 0)
        self.assertEqual(rep["generators"], 1)
        skipped = [g["skipped"] for g in rep["events"][0]["particles"] if "skipped" in g]
        self.assertEqual(len(skipped), 4)
        self.assertTrue(any("vacuum never emits" in s for s in skipped))
        self.assertTrue(any("parts" in n for n in rep["notes"]))
        self.assertIs(packer.effect(dep)[0], 0)   # shared, not packed twice
        g = struct.unpack("<8B6HI11f8f6f8f4f3f2I", packer.gens[0])
        kind, blend, location, dist = g[:4]
        self.assertEqual((kind, blend, location, dist), (ea.GEN_PART, 1, 0, ea.DIST.index("constant")))
        f = g[15:]
        life_at = 11 + 8 + 6
        self.assertEqual(f[life_at:life_at + 2], (1.0, 1.5))
        self.assertEqual(f[life_at + 3], 1.0)                       # fade out
        drag_k, grav = f[life_at + 8], f[life_at + 9]
        self.assertAlmostEqual(drag_k, 10.0 / (100.0 + 0.0011 * 118613.34), places=5)   # point_physics.c: friction / (mass + air)
        self.assertAlmostEqual(grav, -0.0035651792 * 900 * 0.1, places=5)               # rises: buoyancy > 0
        self.assertEqual(f[life_at + 10], 4.0)                      # lod cutoff (fade end size)
        self.assertEqual(g[14] & ea.FXG["SELF_ILLUM"], ea.FXG["SELF_ILLUM"])
        e = struct.unpack("<I2B2b6H", packer.effects[0])
        self.assertEqual(e[1], ea.GEN_PART)
        self.assertEqual(e[8], 1)   # one generator

    def test_attached_physics(self):
        """particles.c :731-759: an attached particle has no gravity and drags by friction / its own mass."""
        drag, grav, _ = ea.pphy_numbers(pphy(mass=50.0, friction=20.0, gravity=0.5), attached=True)
        self.assertEqual(grav, 0.0)
        self.assertAlmostEqual(drag, 20.0 / 50.0)
        drag, grav, _ = ea.pphy_numbers(pphy(flags=1 << 5))   # no gravity
        self.assertEqual(grav, 0.0)

    def test_pctl_keys(self):
        """particle states as keys: t0 / t1 sum durations and transitions at the lower and upper bounds; the last t1 is the death."""
        def pstate(name, d, tr, scale):
            return {"name": name, "duration bounds": d, "transition time bounds": tr, "bitmaps": FakeDep(FakeTag(7, "bitmap test", {}, "bitm")),
                    "sequence index": 0, "scale": scale, "animation rate": (0.0, 0.0), "rotation rate": (1.0, 2.0),
                    "color 1": (0.0, 1.0, 1.0, 1.0), "color 2": (0.5, 1.0, 1.0, 1.0), "radius multiplier": 1.0, "point physics": pphy(),
                    "framebuffer blend function": "alpha blend"}
        tstate = {"name": "on", "duration bounds": (3.0, 5.0), "transition time bounds": (0.0, 0.0), "particle creation rate": 15.0,
                  "minimum particle count": 1.0, "scale multiplier": 1.0, "color multiplier": (0.5, 1.0, 1.0, 1.0), "animation rate multiplier": 1.0,
                  "rotation rate multiplier": 1.0, "radius multiplier": 1.0, "particle creation physics": "jet"}
        ptype = {"name": "steam", "flags": 1, "initial particle count": 0, "complex sprite render mode": "rotational", "radius": 0.1,
                 "physics constants": [{"k": 45.0}, {"k": 0.0355}, {"k": 1.0}], "states": [tstate],
                 "particle states": [pstate("jet", (0.0, 0.0), (0.5, 0.5), (0.001, 0.002)), pstate("cloud", (0.0, 0.0), (1.0, 1.2), (0.01, 0.02)),
                                     pstate("death", (0.0, 0.0), (0.0, 0.0), (0.03, 0.05))]}
        packer = ea.Packer(ea.Sheets(bitmaps_json()))
        index, rep = packer.effect(FakeDep(FakeTag(20, "pctl test", {"particle types": [ptype]}, "pctl")))
        self.assertEqual(rep["generators"], 1)
        keys = [struct.unpack("<4f2f4f4f2f2f2fHBx", k) for k in packer.keys]
        self.assertEqual([tuple(round(v, 5) for v in k[:4]) for k in keys], [(0, 0, 0, 0), (0.5, 0.5, 0.5, 0.5), (1.5, 1.7, 1.5, 1.7)])
        half_px = (0.25 * 128 + 0.25 * 64) / 2 / 2   # mean sprite pixel extent / 2 (the two sub-bitmaps)
        self.assertAlmostEqual(keys[1][4], 0.01 * half_px, places=5)
        self.assertAlmostEqual(keys[0][18], 10.0 / ((100.0 + 0.0011 * 118613.34) * 0.1), places=4)   # drag at the type radius
        ts = struct.unpack("<4f2f7fB3x", packer.tstates[0])
        self.assertEqual(ts[4:6], (15.0, 1.0))
        self.assertEqual(ts[13], ea.CREATE.index("jet"))
        g = struct.unpack("<8B6HI11f8f6f8f4f3f2I", packer.gens[0])
        self.assertEqual(g[14] & (ea.FXG["ROTATIONAL"] | ea.FXG["TYPE_LOOP"]), ea.FXG["ROTATIONAL"] | ea.FXG["TYPE_LOOP"])
        self.assertEqual(tuple(round(v, 4) for v in g[-5:-2]), (45.0, 0.0355, 1.0))


def built(name):
    try:
        import halotags as ht
        if not ht.config().get("HALO_XISO"):
            return False
    except Exception:
        return False
    b = ROOT / "assets_build" / name
    return (b / "placements.json").is_file() and (b / "bitmaps.json").is_file() and any((b / "bsp").glob("*.pl"))


def staged_copy(name, tmp):
    """The exporter's inputs only, in a temp root: it writes bsp/*.att and attachments.json there, never into assets_build."""
    src, dst = ROOT / "assets_build" / name, Path(tmp) / name
    (dst / "bsp").mkdir(parents=True)
    for f in ("placements.json", "bitmaps.json", "vehicles.json"):
        if (src / f).is_file():
            shutil.copy2(src / f, dst / f)
    for f in (src / "bsp").glob("*.pl"):
        shutil.copy2(f, dst / "bsp" / f.name)
    return dst


@unittest.skipUnless(built("a10"), "a10 assets / HALO_XISO not available")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class A10(unittest.TestCase):
    def test_a10_emitters(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = staged_copy("a10", tmp)
            report = ea.build("a10", root, strict=True)
            rows = {b: r["rows"] for b, r in report["bsps"].items()}
            ids = {r["id"] for b in rows.values() for r in b}
            names = {p["id"]: p["name"] for p in report["placements"]}
            named = {names.get(i) for i in ids}
            for n in ("cryo_explosion_steam_1", "blam_steam_1", "blam_steam_2", "blam_steam_flame_1", "cryotube_1_steam_1"):
                self.assertIn(n, named, n)
            flames = sum(1 for b in rows.values() for r in b if r["tag"].endswith("burning_flame\\effects\\burning"))
            self.assertGreaterEqual(flames, 22)   # 21 burning_flame + 1 nondynamic, some rows held by two BSPs
            self.assertEqual(report["missing_markers"], [])
            for short in report["bsps"]:
                blob = (root / "bsp" / f"{short}.att").read_bytes()
                t = ea.unpack_dcat(blob)
                self.assertEqual(len(t["insts"]), len(rows[short]))
            # no vacuum particle survives (effects.c :2595-2631)
            for eff in report["effects"].values():
                for ev in eff.get("events", []):
                    for g in ev["particles"]:
                        self.assertTrue("skipped" in g or g["kind"] == "part")


@unittest.skipUnless(built("a30"), "a30 assets / HALO_XISO not available")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class A30(unittest.TestCase):
    def test_a30_emitters(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = staged_copy("a30", tmp)
            report = ea.build("a30", root, strict=True)
            rows = [r for b in report["bsps"].values() for r in b["rows"]]
            smolder = {r["id"] for r in rows if r["tag"].endswith("smoldering_debris") and not r["id"].startswith("cinematic:")}   # placements, not the cutscene template
            self.assertEqual(len(smolder), 54)   # every smoldering_debris placement
            self.assertTrue(any(r["id"].startswith("vehicle_type:") and r["tag"] == "effects\\retro rockets" for r in rows))
            self.assertTrue(any(r["id"].startswith("vehicle_type:") and r["tag"].endswith("burning big debris") for r in rows))
            self.assertTrue(any(r["tag"].endswith("lingering smoke") for r in rows))
            self.assertEqual(report["missing_markers"], [])


if __name__ == "__main__":
    unittest.main()
