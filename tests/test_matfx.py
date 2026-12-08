"""Material effects (docs/archive/campaign/CAMPAIGN_PRESENTATION.md, "Material effects"): the matfx.bin exporter (tools/assets/export_matfx.py) and the C
runtime (tests/matfx_test.c over src/matfx.c + src/fx.c). Synthetic fixtures; the real-map checks skip when the maps are not built.
Run: python -m unittest tests.test_matfx"""
import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
from tests import invader_defs   # the invader schema: a named skip before the first reader (a KeyError without the definitions)
INVADER = invader_defs.present()
if INVADER:
    import export_matfx as em   # noqa: E402
else:
    em = None


def emitter(count, distribution=0, scale_a=0, velocity=(0.5, 0.5), tint_lower=(0.25, 0.0, 0.5, 0.5), tint_upper=(0.75, 0.0, 1.0, 1.0), environment=0):
    return dict(part=0, flags=0, distribution=distribution, environment=environment, disposition=0, camera=0, count=count, scale_a=scale_a, scale_b=0,
                direction=(1.0, 0.0, 0.0), offset=(0.0, 0.0, 0.0), distribution_radius=(0.0, 0.0), velocity=velocity, cone=0.0,
                angular_velocity=(0.0, 0.0), radius=(0.1, 0.1), tint_lower=tint_lower, tint_upper=tint_upper)


def event(first, count, skip=0.0, duration=(0.0, 0.0)):
    return dict(skip=skip, delay=(0.0, 0.0), duration=duration, first_emitter=first, emitter_count=count)


def fixture(bad_index=False):
    """matfx_test.c's fixture: foot 0 run/water -> recipe 0 (10 particles at once); foot 1 (vehicle foot of vehi 1234) slip/dirt -> recipe 1
    (event 0: 8 particles scaled by scale_a, skip 0.99; event 1: 10 over 1 s), metallic/metal -> recipe 2 (3, then an always skipped event);
    foot 0 walk on material 3 -> recipe 3 (5 particles, `air only`), material 4 -> recipe 4 (5 particles, `water only`: effects.c :2595)."""
    feet = [[[None] * em.MATERIALS for _ in range(em.EVENTS)] for _ in range(3)]
    feet[2][0][0] = 0   # a vehicle death effect (53 VF1): foot 2, event 0 material 0, keyed by the EFFECT's tag 9000 in the vehis rows: recipe 0 (10 particles at once)
    feet[0][1][28] = 9 if bad_index else 0
    feet[1][9][0] = 1
    feet[1][10][7] = 2
    feet[0][0][3] = 3
    feet[0][0][4] = 4
    emitters = [emitter((10, 10)), emitter((8, 8), scale_a=(1 << 5) | (1 << 6)), emitter((10, 10), distribution=2), emitter((3, 3)), emitter((5, 5)),
                emitter((5, 5), environment=1), emitter((5, 5), environment=2)]
    events = [event(0, 1), event(1, 1, skip=0.99), event(2, 1, duration=(1.0, 1.0)), event(3, 1), event(4, 1, skip=1.0), event(5, 1), event(6, 1)]
    recipes = [(0, 1), (1, 2), (3, 2), (5, 1), (6, 1)]
    parts = [dict(bitmap=777, first_sprite=0, sprite_count=2, blend=0, orientation=0, flags=0, life=(1.5, 2.0), fade_in=0.0, fade_out=0.5,
                  radius_animation=(0.75, 2.75), grav=3.0, drag_k=0.25)]
    sprites = [(0, (0.0, 0.0, 0.5, 0.5)), (1, (0.5, 0.5, 1.0, 1.0))]
    return em.pack_matfx(feet, 1, [(1234, 1), (9000, 2)], recipes, events, emitters, parts, sprites)


class Node(dict):
    """A halotags-like node: node["field"]."""


class Dep:
    def __init__(self, node, index=1, path="p"):
        self.tag = type("Tag", (), {"node": node, "index": index})()
        self.path = path

    def __bool__(self):
        return True


@unittest.skipUnless(INVADER, invader_defs.REASON)
class ExporterTests(unittest.TestCase):
    def test_round_trip(self):
        data = fixture()
        back = em.read_matfx(data)
        self.assertEqual(back["vehicle_foot"], 1)
        self.assertEqual(back["vehis"], [(1234, 1), (9000, 2)])
        self.assertEqual(back["feet"][2][0][0], 0)
        self.assertEqual(back["feet"][0][1][28], 0)
        self.assertEqual(back["feet"][1][10][7], 2)
        self.assertIsNone(back["feet"][0][0][28])
        self.assertEqual(back["recipes"], [(0, 1), (1, 2), (3, 2), (5, 1), (6, 1)])
        self.assertEqual(back["emitters"][1]["scale_a"], 0x60)
        self.assertEqual(back["emitters"][2]["distribution"], 2)
        self.assertAlmostEqual(back["events"][1]["skip"], 0.99, places=6)
        self.assertEqual(back["parts"][0]["bitmap"], 777)
        self.assertEqual(back["sprites"][1][0], 1)
        with self.assertRaises(ValueError):
            em.read_matfx(data[:-1])

    def test_row_sizes(self):
        self.assertEqual(len(fixture()), em.matfx_size(3, 2, 5, 7, 7, 1, 2))
        self.assertEqual((em.EMITTER_SIZE, em.PART_SIZE, em.EVENT_SIZE, em.SPRITE_SIZE), (112, 44, 24, 20))

    def test_part_sprites(self):
        entry = {"sequences": [{"first": 0, "count": 0, "sprites": [{"bitmap": 0, "left": 0, "right": 0.5, "top": 0, "bottom": 0.5}]},
                               {"first": 0, "count": 0, "sprites": [{"bitmap": 1, "left": 0.5, "right": 1, "top": 0, "bottom": 1}]},
                               {"first": 3, "count": 2, "sprites": []}]}
        loop_only = Node({"first sequence index": 0, "initial sequence count": 0, "looping sequence count": 2})
        self.assertEqual(em.part_sprites(entry, loop_only), [(0, (0, 0, 0.5, 0.5)), (1, (0.5, 0, 1, 1))])
        initial = Node({"first sequence index": 1, "initial sequence count": 1, "looping sequence count": 1})
        self.assertEqual(em.part_sprites(entry, initial), [(1, (0.5, 0, 1, 1))])
        plain = Node({"first sequence index": 2, "initial sequence count": 0, "looping sequence count": 1})
        self.assertEqual(em.part_sprites(entry, plain), [(3, (0, 0, 1, 1)), (4, (0, 0, 1, 1))])
        past = Node({"first sequence index": 9, "initial sequence count": 0, "looping sequence count": 1})
        self.assertEqual(em.part_sprites(entry, past), [(3, (0, 0, 1, 1)), (4, (0, 0, 1, 1))])   # sequence_index PIN(0, count - 1)

    def test_part_physics(self):
        pphy = Node({"flags": 0, "mass scale": 343978.71875, "air gravity scale": -0.9992416501045227, "air friction": 2000.0})
        grav, drag_k = em.part_physics(Node({"physics": Dep(pphy)}))
        self.assertAlmostEqual(grav, 0.0035651792 * 900 * 0.9992416501045227, places=5)
        self.assertAlmostEqual(drag_k, 2000.0 / (343978.71875 + 0.0011 * 118613.34), places=7)
        pphy["flags"] = em.PPHY_NO_GRAVITY
        self.assertEqual(em.part_physics(Node({"physics": Dep(pphy)}))[0], 0.0)
        self.assertEqual(em.part_physics(Node({"physics": None})), (0.0, 0.0))

    def test_vehicle_materials_with_any_share(self):
        """b30: sand covers 0.66% of b30a's floors, under export_footsteps' 1%; the vehicle foot keeps it, the feet do not."""
        with tempfile.TemporaryDirectory() as tmp:
            bsp = Path(tmp) / "bsp"
            bsp.mkdir()
            (bsp / "x.materials.json").write_text(json.dumps({"walkable_area": {"28": 990.0, "1": 6.6, "7": 3.4, "255": 50.0}}))
            row = lambda effect: {"effect": effect}   # noqa: E731
            vehicle = {"effects": [{"materials": [row(None)] * 32} for _ in range(9)] +
                       [{"materials": [row(True) if m in (0, 1, 7) else row(None) for m in range(32)]}]}
            kept, extra, share = em.material_sets(Path(tmp), vehicle)
            self.assertEqual(kept, {28})
            self.assertEqual(extra, {0, 1, 7})   # dirt (0) has no floor at all: kept anyway, the tyres' default dust (src/matfx.h MATFX_MATERIAL_DUST)


@unittest.skipUnless(INVADER, invader_defs.REASON)
class RuntimeTests(unittest.TestCase):
    def test_c_runtime(self):
        compiler = shutil.which(os.environ.get("CC", "gcc"))
        if not compiler:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as d:
            tmp = Path(d)
            good = fixture()
            (tmp / "good.bin").write_bytes(good)
            (tmp / "truncated.bin").write_bytes(good[:-3])
            (tmp / "bad_index.bin").write_bytes(fixture(bad_index=True))
            exe = tmp / "matfx_test.exe"
            subprocess.run([compiler, "-std=gnu17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + str(ROOT / "src"),
                            "-I" + str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/matfx_test.c"), str(ROOT / "src/matfx.c"), str(ROOT / "src/vehicle_fx_density.c"),
                            str(ROOT / "src/fx.c"), "-lm", "-o", str(exe)], check=True)
            run = subprocess.run([str(exe), "good.bin", "truncated.bin", "bad_index.bin"], capture_output=True, text=True, cwd=tmp)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("matfx_test: ok", run.stdout)


@unittest.skipUnless(INVADER, invader_defs.REASON)
class RealMapTests(unittest.TestCase):
    def check_map(self, name, water, vehicle):
        path = ROOT / "assets_build" / name / "sfx" / "matfx.bin"
        report = ROOT / "assets_build" / name / "footsteps.json"
        if not path.exists() or not report.exists():
            self.skipTest(f"{name} matfx not built")
        data = em.read_matfx(path.read_bytes())
        feet = json.loads(report.read_text(encoding="utf-8"))["feet"]
        side = ROOT / "assets_build" / name / "matfx.json"
        report_json = json.loads(side.read_text(encoding="utf-8")) if side.exists() else {}
        proj = report_json.get("projectile_water", {})
        death = report_json.get("vehicle_death", {})
        first_proj = len(feet) + (1 if data["vehicle_foot"] is not None else 0)
        first_death = first_proj + len(proj)
        thrusters = report_json.get("vehicle_thrusters", {})   # 2026-10-30: one foot per vehi `effect` (hover thrusters), after the death feet
        flood = report_json.get("flood_death", {})   # #111: one foot per Flood death effect, after the thruster feet
        self.assertEqual(len(data["feet"]), first_death + len(death) + len(thrusters) + len(flood), "foot order of footsteps.bin, the vehicle foot, one foot per projectile water response, one per vehicle death effect, one per vehicle thruster effect, then one per Flood death effect")
        first_thruster = first_death + len(death)
        first_flood = first_thruster + len(thrusters)
        self.assertEqual(sorted(t for t, f in data["vehis"] if f >= first_flood), sorted(em.FLOOD_KEYS[r] for r in flood))
        for f in range(first_death, len(data["feet"])):   # a death effect foot or a thruster effect foot (the same shape: event 0 / material 0): event 0 on material 0 only (damage.c object_deplete_body :549), keyed by the effect's tag
            self.assertIsNotNone(data["feet"][f][0][0], f"death foot {f} has its recipe")
            for e in range(em.EVENTS):
                for m in range(em.MATERIALS):
                    if (e, m) != (0, 0):
                        self.assertIsNone(data["feet"][f][e][m], f"{name} death foot {f} event {e} material {m}")
        self.assertEqual(sum(1 for t, f in data["vehis"] if first_death <= f < first_thruster), len(death), "each death effect tag is listed with its foot")
        self.assertEqual(sum(1 for t, f in data["vehis"] if first_thruster <= f < first_flood), len(thrusters), "each thruster effect vehi (tag | 0x80000000) is listed with its foot")
        self.assertTrue(all(t & 0x80000000 for t, f in data["vehis"] if f >= first_thruster))
        for f in range(first_proj, first_death):   # a projectile foot: effects on material 28 only (projectiles.c :1759, :1775, :1465)
            self.assertTrue(any(data["feet"][f][e][28] is not None for e in range(3)), f"projectile foot {f} has a water effect")
            for e in range(em.EVENTS):
                for m in range(em.MATERIALS):
                    if m != 28 or e > 2:
                        self.assertIsNone(data["feet"][f][e][m], f"{name} projectile foot {f} event {e} material {m}")
        self.assertEqual(sum(1 for t, f in data["vehis"] if first_proj <= f < first_death), len(proj), "each projectile tag is listed with its foot")
        if water:
            self.assertIsNotNone(data["feet"][0][1][28], "the player's run in water has the splash")
        for f in range(len(feet)):   # no foot dust: a biped foot has an effect only on water (Halo CE tags)
            for e in range(em.EVENTS):
                for m in range(em.MATERIALS):
                    if m != 28:
                        self.assertIsNone(data["feet"][f][e][m], f"{name} foot {f} event {e} material {m}")
        if vehicle:
            self.assertIsNotNone(data["vehicle_foot"])
            self.assertTrue(data["vehis"])

    def test_b30(self):
        self.check_map("b30", water=True, vehicle=True)

    def test_a30(self):
        self.check_map("a30", water=True, vehicle=True)

    def test_c10(self):
        self.check_map("c10", water=True, vehicle=False)


@unittest.skipUnless(INVADER, invader_defs.REASON)
class FloodDeath(unittest.TestCase):
    """#111: the Flood's death effects ride matfx.bin under fixed keys, capped; level.c plays them on the death, the pop and an explosion's hit."""
    def test_caps(self):
        rows = [{"count": (30, 30)}, {"count": (30, 30)}, {"count": (10, 12)}, {"count": (1, 1)}]
        self.assertEqual(em.cap_counts(rows, 12), 73)
        self.assertLessEqual(sum(r["count"][1] for r in rows), 14)
        self.assertTrue(all(r["count"][1] >= 1 for r in rows))
        self.assertEqual(em.FLOOD_CAPS, {"infection": 12, "carrier": 20, "area": 8})

    def test_keys_match_runtime(self):
        h = (ROOT / "src" / "matfx.h").read_text(encoding="utf-8")
        for name, role in (("INFECTION", "infection"), ("CARRIER", "carrier"), ("AREA", "area")):
            self.assertIn("#define MATFX_FLOOD_%-10s0x%08Xu" % (name, em.FLOOD_KEYS[role]), h)

    def test_level_hooks(self):
        level = (ROOT / "src" / "level.c").read_text(encoding="utf-8")
        self.assertIn("if(kind&(GP_EVENT_ACTOR_HURT|GP_EVENT_ACTOR_DEAD|GP_EVENT_CARRIER_BURST)) flood_fx_event(kind,id,pos,target);", level)
        self.assertIn("const int blast=kind==GP_EVENT_ACTOR_DEAD && a->death_kind==GP_HIT_EXPLOSION;", level)   # #153 Lead 2026-11-09: a blast HURT pops nothing
        self.assertIn("(hit && hit->kind == GP_HIT_EXPLOSION ? 2.0f : 0.0f)", (ROOT / "src" / "gameplay.c").read_text(encoding="utf-8"))

    def test_sounds_die_first_last_of_the_gameplay_sounds(self):
        """#111 add-on (Lead option A; rank voices > vehicle loops > these > variety, Lead 2026-11-08 after her c20 b72 boot lost vehl0): one permutation each, the die before
        the boom, after the chatter and the vehicle loops on every map, the variety leaves their bytes and the late vehicle loops' free, a refusal names the map and bytes."""
        level = (ROOT / "src" / "level.c").read_text(encoding="utf-8")
        body = level[level.index("static void flood_sounds_preload("):]
        body = body[:body.index("\n}\n")]
        self.assertIn("sfx_preload_n(flood_snd[k], 1) < 0", body)
        self.assertIn('{ "infection die", "carrier_boom" }', body)
        self.assertIn("NOT loaded on %s (%lu B;", body)
        self.assertNotIn("if (campaign_mode && !variety_cap_bytes()) flood_sounds_preload(", level)
        self.assertNotIn("if (campaign_mode && variety_cap_bytes()) flood_sounds_preload(", level)
        at = level.index("flood_sounds_preload(name, variety_cap_bytes() ? chatter_headroom_bytes() : AICA_LAZY_HEADROOM);")
        self.assertEqual(level.count("flood_sounds_preload(name,"), 1)
        for tier in ("!chatter_first) { sfx_set_preload_headroom(chatter_headroom_bytes()); aivox_prepare_chatter(&aivox); }",
                     "const int vs_ok = vehsound_load(map_file(\"sfx/vehsfx.bin\"), vehicle_sound_marker, NULL);", "vehsound_set_no_vehicles(0);"):
            self.assertLess(level.index(tier), at, tier)
        self.assertLess(at, level.index("if (firefight_mode && ov_load(map_file(\"sfx/outpost_voice.bin\")) == 0) ov_prepare();"))
        variety = level.index("for (unsigned i = 0; i < aica_variety_n")
        self.assertLess(level.index("sfx_set_preload_headroom(AICA_LAZY_HEADROOM + sound_reserve_bytes());"), variety)
        self.assertLess(variety - level.index("sfx_set_preload_headroom(AICA_LAZY_HEADROOM + sound_reserve_bytes());"), 200)
        reserve = level[level.index("static uint32_t sound_reserve_bytes(void) {"):]
        reserve = reserve[:reserve.index("\n}\n")]
        self.assertIn('!strncmp(b.name, "vehl", 4) && sfx_block_in_area(i)) bytes += sfx_block_need_bytes(b.first, b.count);', reserve)
        self.assertIn("flood += sfx_first_bytes(flood_snd[k]);", reserve)
        self.assertIn("return bytes + flood + (flood ? FLOOD_RESERVE_SLACK : 0u);", reserve)   # #111 b2 c20_4: the late chatter took the last 3.8 KB of the reserve
        self.assertIn("#define FLOOD_RESERVE_SLACK (8u * 1024u)", level)
        self.assertNotIn("flood_slack_table", level)   # #111 b6 d20_muster: a 40 KB row never bound (variety whole); d20 loads its chatter first (src/aica_tiers.h, test_aica_tiers.py)
        self.assertIn("flood_pop_at(FP_KIND_INFECTION,centre,FP_BODY_R_INFECTION,flood_snd[0]);", level)   # #153: the flood pops (flood_pop.c), not matfx
        self.assertIn("flood_pop_at(FP_KIND_CARRIER,pos,FP_BODY_R_CARRIER,flood_snd[1]);", level)


if __name__ == "__main__":
    unittest.main()
