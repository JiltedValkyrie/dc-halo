"""#320 Move actor here: the spot a click ray gives (floor, kept height, slope, inside geometry, headroom, no floor), State.move_actor_to (offset, cap, undo, Reset,
warnings that follow the offset), the menu wiring. A stand-in for arena_bake.Coll, so no assets are needed."""
import math
import struct
import sys
import tempfile
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / "tests"))

from tools.mapeditor import movehere as MH  # noqa: E402
from tools.mapeditor import state as S  # noqa: E402
import test_mapeditor_state as TS  # noqa: E402
import test_mapeditor_core as TC  # noqa: E402

cp = S.cp


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8", errors="replace")


class Flat:
    """Solid below z = 0; a wall box x >= 10; an optional beam (solid slab) over the floor at 1.0 .. 1.2 for x in 20 .. 30."""
    def __init__(self, beam=False):
        self.beam = beam

    def solid(self, p):
        if p[2] < 0.0 or p[0] >= 40.0:
            return True
        return self.beam and 20.0 <= p[0] < 30.0 and 1.0 <= p[2] < 1.2


class Ramp:
    """Solid below z = tan(angle) * x for x >= 0, flat before."""
    def __init__(self, deg):
        self.k = math.tan(math.radians(deg))

    def solid(self, p):
        return p[2] < max(0.0, p[0]) * self.k


class Spots(unittest.TestCase):
    def test_a_click_on_the_floor_puts_the_actor_on_it_with_no_problems(self):
        spot = MH.spot_from_ray(Flat(), (3.0, 4.0, 5.0), (0.0, 0.0, -1.0), (0.0, 0.0, 0.0))
        self.assertEqual(spot.point, (3.0, 4.0, 0.0))
        self.assertEqual(spot.checks, [])
        self.assertAlmostEqual(spot.slope, 0.0, places=1)

    def test_the_height_above_the_floor_is_kept(self):
        spot = MH.spot_from_ray(Flat(), (3.0, 4.0, 5.0), (0.0, 0.0, -1.0), (0.0, 0.0, 0.6))      # hovering 0.6 wu up
        self.assertAlmostEqual(spot.point[2], 0.6, places=2)

    def test_an_actor_far_above_any_floor_is_not_lifted(self):
        self.assertEqual(MH.own_ground(Flat(), (0.0, 0.0, 9.0)), 0.0)

    def test_a_steep_floor_is_not_walkable(self):
        spot = MH.spot_from_ray(Ramp(60), (5.0, 0.0, 20.0), (0.0, 0.0, -1.0), (0.0, 0.0, 0.0))
        self.assertIn("move_not_walkable", [c for c, _t in spot.checks])
        self.assertAlmostEqual(spot.slope, 60.0, delta=3.0)
        gentle = MH.spot_from_ray(Ramp(20), (5.0, 0.0, 20.0), (0.0, 0.0, -1.0), (0.0, 0.0, 0.0))
        self.assertNotIn("move_not_walkable", [c for c, _t in gentle.checks])

    def test_a_low_beam_is_a_low_ceiling_and_a_body_in_a_slab_is_inside_geometry(self):
        beam = MH.spot_from_ray(Flat(beam=True), (25.0, 0.0, 5.0), (0.0, 0.0, -1.0), (0.0, 0.0, 0.0))
        self.assertEqual(beam.point[2], 1.2)                                  # the click lands on top of the slab; the floor under it is the slab
        under = MH.check_spot(Flat(beam=True), MH.Spot((25.0, 0.0, 0.0), 0.0))
        self.assertIn("move_low_ceiling", [c for c, _t in under])
        class Slab(Flat):
            def solid(self, p):
                return p[2] < 0.0 or 0.2 <= p[2] < 0.5
        inside = MH.check_spot(Slab(), MH.Spot((3.0, 0.0, 0.0), 0.0))
        self.assertIn("move_inside_geometry", [c for c, _t in inside])

    def test_no_floor_and_no_hit(self):
        none = MH.check_spot(Flat(), MH.Spot((0.0, 0.0, 3.0), None))
        self.assertEqual([c for c, _t in none], ["move_no_floor"])
        self.assertIsNone(MH.spot_from_ray(Flat(), (0.0, 0.0, 1.0), (0.0, 0.0, 1.0), (0.0, 0.0, 0.0)))   # up into the sky

    def test_the_module_has_no_qt_or_gl(self):
        text = read("tools/mapeditor/movehere.py")
        self.assertNotIn("PySide6", text)
        self.assertNotIn("OpenGL", text)


class StateMove(TS.StateCase):
    def setUp(self):
        super().setUp()
        self.cut()

    def pos(self, i):
        return tuple(self.state.lookup(self.key(i)).position)

    def test_the_offset_becomes_the_shift_and_facing_stays(self):
        s = self.state
        k = self.key(3)
        e = s.lookup(k)
        base = tuple(e.position)
        r = s.move_actor_to(k, (base[0] + 4.0, base[1] - 2.5, base[2] + 0.5))
        self.assertEqual(r.changed, [k])
        row = cp.actor_override(s.profile, "x10", 3)
        self.assertEqual(list(row["offset"]), [4.0, -2.5, 0.5])
        self.assertNotIn("yaw_offset", row)                                         # nothing turns it
        moved = self.pos(3)
        self.assertEqual(tuple(round(v, 1) for v in moved), (round(base[0] + 4.0, 1), round(base[1] - 2.5, 1), round(base[2] + 0.5, 1)))
        # a second move adds to the held offset: the point is where he ends up
        s.move_actor_to(k, (moved[0] + 1.0, moved[1], moved[2]))
        self.assertEqual(list(cp.actor_override(s.profile, "x10", 3)["offset"]), [5.0, -2.5, 0.5])

    def test_past_the_cap_the_move_is_refused_with_the_reason(self):
        s = self.state
        k = self.key(3)
        base = tuple(s.lookup(k).position)
        r = s.move_actor_to(k, (base[0] + cp.OFFSET_MAX + 50.0, base[1], base[2]))
        self.assertEqual(r.changed, [])
        self.assertTrue(r.skipped and str(cp.OFFSET_MAX).rstrip("0").rstrip(".") in r.skipped[0][1])
        self.assertFalse(cp.actor_override(s.profile, "x10", 3))

    def test_a_gameplay_marker_is_not_moved(self):
        r = self.state.move_actor_to("gp:skull:x", (0.0, 0.0, 0.0))
        self.assertEqual(r.changed, [])
        self.assertTrue(r.skipped)

    def test_changed_mark_undo_and_reset(self):
        s = self.state
        k = self.key(3)
        base = tuple(s.lookup(k).position)
        s.move_actor_to(k, (base[0] + 2.0, base[1], base[2]))
        self.assertTrue(cp.actor_override(s.profile, "x10", 3))                # "changed from the original" = the row exists
        self.assertFalse(s.saved_for_build)
        s.undo()
        self.assertFalse(cp.actor_override(s.profile, "x10", 3))
        s.redo()
        s.set_offset([k], 0, 0, 0)                                                  # Details > MOVE > Reset
        self.assertEqual(tuple(round(v, 2) for v in self.pos(3)), tuple(round(v, 2) for v in base))

    def test_warnings_show_in_issues_and_follow_the_offset(self):
        s = self.state
        k = self.key(3)
        base = tuple(s.lookup(k).position)
        s.move_actor_to(k, (base[0] + 2.0, base[1], base[2]), [("move_not_walkable", "Not walkable: test"), ("move_inside_geometry", "Inside geometry: test")])
        codes = [i.code for i in s.issues() if i.code.startswith("move_")]
        self.assertEqual(codes, ["move_not_walkable", "move_inside_geometry"])
        self.assertTrue(all(i.severity == cp.WARNING and i.keys == [k] for i in s.issues() if i.code.startswith("move_")))
        s.set_offset([k], 9.0)                                                      # a nudge by hand: the spot is not the one that was checked
        self.assertEqual([i.code for i in s.issues() if i.code.startswith("move_")], [])
        s.undo()
        self.assertEqual([i.code for i in s.issues() if i.code.startswith("move_")], [])   # dropped for good


class SpawnBake(unittest.TestCase):
    """#320 D2: the profile offset of an AI spawn, the bake (convert_campaign.apply_spawn_offsets) and the editor reading the package back."""
    def cc(self):
        from tools.mapeditor import ensure_asset_tools
        ensure_asset_tools()
        import convert_campaign as cc
        return cc

    def rows(self, cc):
        wps = [3, 0, 0, 6, 0, 0] + [0] * 18
        return [struct.pack(cc.SPAWN_ROW, 0, 0, 0, 0xFFFFFFFF, 208, 207, 0, 2, 2, 5, 5, 0, 1.0, 2, *wps, 0),
                struct.pack(cc.SPAWN_ROW, 1, 0, 1, 0xFFFFFFFF, 2000, 2001, 1, 1, 1, 50, 5, 0, 0.0, 0, *[0] * 24, 0)]

    def test_only_the_start_moves_waypoints_facing_and_flags_stay(self):
        cc = self.cc()
        rows, manifest = self.rows(cc), [{"id": 0}, {"id": 1}]
        self.assertEqual(cc.apply_spawn_offsets(rows, manifest, {0: (1.0, 2.0, 0.5), 9: (1, 1, 1)}), 1)      # an id past the rows is ignored
        r = struct.unpack(cc.SPAWN_ROW, rows[0])
        self.assertEqual(r[9:13], (6.0, 7.0, 0.5, 1.0))                                                       # x y z, facing
        self.assertEqual((r[13], r[14:20], r[38]), (2, (3.0, 0.0, 0.0, 6.0, 0.0, 0.0), 0))                  # waypoints and flags untouched
        self.assertEqual(manifest[0]["offset"], [1.0, 2.0, 0.5])
        self.assertNotIn("offset", manifest[1])
        self.assertEqual(rows[1], self.rows(cc)[1])

    def test_the_profile_rows_become_offsets_and_zero_is_nothing(self):
        cc = self.cc()
        p = {"spawns": [{"id": 3, "offset": [1, -2, 0.5]}, {"id": 4, "offset": [0, 0, 0]}, {"id": 5, "disabled": True}]}
        self.assertEqual(cc.spawn_offsets(p), {3: (1.0, -2.0, 0.5)})
        self.assertEqual(cc.spawn_offsets(None), {})

    def test_the_editor_recovers_the_scenario_position_from_the_manifest(self):
        cc = self.cc()
        from tools.mapeditor import gameplay as G
        t = TC.GameplayLayerTests("test_read_package_and_entities")
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "a10.dccp"
            path.write_bytes(t.package())
            pkg = cc.read_package(path)
        grunt, marine = "characters\\grunt\\grunt", "characters\\marine\\marine"
        audit = {"spawns": [{"id": 0, "encounter": "cryo", "squad": "grunts", "unit": grunt, "model": 208, "bsp": 0, "offset": [1.0, 2.0, 0.5]},
                            {"id": 1, "encounter": "cryo", "squad": "marines", "unit": marine, "model": 2000, "bsp": 1}]}
        inv = {"encounters": [{"name": "cryo", "squads": [{"name": "grunts"}, {"name": "marines"}]}], "object names": [{"name": "a"}, {"name": "b"}, {"name": "door_1"}]}
        ents = {e.key: e for e in G.build_entities(pkg, audit, inv, ["a10a", "a10b"], lambda p: [0], {208: grunt})}
        self.assertEqual(ents["gp:spawn:0"].position, (4.0, 3.0, -0.5))                                      # the package holds 5, 5, 0: minus what the last bake added
        self.assertEqual(ents["gp:spawn:1"].position, (50.0, 5.0, 0.0))
        self.assertEqual(ents["gp:spawn:0"].marker.points, ((3.0, 0.0, 0.0), (6.0, 0.0, 0.0)))

    def test_profile_row_offset_upgrade_validator_and_text(self):
        p = cp.default_profile()
        cp.set_spawn_override(p, 3, "cryo", "grunts", offset=[1, 2, 0.5])
        self.assertEqual(p["spawns"], [{"id": 3, "encounter": "cryo", "squad": "grunts", "offset": [1.0, 2.0, 0.5]}])
        cp.set_spawn_override(p, 3, "cryo", "grunts", offset=[0, 0, 0])
        self.assertEqual(p["spawns"], [])                                                                      # no change left: no row
        up = cp.upgrade_profile({"schema": 3, "actors": [], "placements": [], "spawns": [{"id": 3, "offset": [0, 0, 0]}, {"id": 4, "offset": [1, 0, 0]}]})
        self.assertEqual([r["id"] for r in up["spawns"]], [4])
        issues = []
        cp._check_spawn({"id": 3, "offset": [900, 0, 0]}, None, issues, set())
        self.assertIn("offset_invalid", [i.code for i in issues])
        issues = []
        cp._check_spawn({"id": 3, "offset": [1, 0, 0], "encounter": "cryo", "squad": "grunts"}, TS.cp.ProfileContext(), issues, set())
        info = [i for i in issues if i.code == "spawn_moved"]
        self.assertEqual(len(info), 1)
        self.assertIn("her request, authoring tool", info[0].message)
        self.assertIn("changes the fight", info[0].message)


class SpawnMove(TS.StateCase):
    def setUp(self):
        super().setUp()
        self.cut("level:a10a")

    def test_an_ai_spawn_moves_its_start_only(self):
        s = self.state
        base = s.lookup("gp:spawn:0").position
        r = s.move_actor_to("gp:spawn:0", (base[0] + 3.0, base[1] - 1.0, base[2]))
        self.assertEqual(r.changed, ["gp:spawn:0"])
        row = cp.spawn_override(s.profile, 0)
        self.assertEqual((row["offset"], row["encounter"], row["squad"]), ([3.0, -1.0, 0.0], "cryo", "grunts"))
        e = s.lookup("gp:spawn:0")
        self.assertEqual(tuple(round(v, 2) for v in e.position), (base[0] + 3.0, base[1] - 1.0, base[2]))
        self.assertEqual(e.marker.points, ((3.0, 0.0, 0.0),))                                                  # the patrol route stays
        self.assertFalse(s.saved_for_build)

    def test_the_other_fields_of_the_spawn_row_are_kept_both_ways(self):
        s = self.state
        s.set_lod(["gp:spawn:0"], S.LOD_IDS["high"])
        s.set_offset(["gp:spawn:0"], 2.0)
        row = cp.spawn_override(s.profile, 0)
        self.assertEqual((row.get("lod"), row.get("offset")), ("high", [2.0, 0.0, 0.0]))
        s.set_offset(["gp:spawn:0"], 0)
        row = cp.spawn_override(s.profile, 0)
        self.assertEqual((row.get("lod"), row.get("offset")), ("high", None))

    def test_turn_and_a_trigger_are_refused_and_the_box_is_enabled(self):
        s = self.state
        self.assertEqual(s.set_offset(["gp:spawn:0"], yaw=30).changed, [])                                    # the facing stays
        self.assertEqual(s.set_offset(["gp:volume:0"], 1).changed, [])
        self.assertTrue(s.shared_fields(["gp:spawn:0"]).offset.enabled)

    def test_undo_and_reset(self):
        s = self.state
        s.move_actor_to("gp:spawn:0", (5.0, 9.0, 0.0))
        s.undo()
        self.assertFalse(cp.spawn_override(s.profile, 0))
        s.redo()
        s.set_offset(["gp:spawn:0"], 0, 0, 0)
        self.assertFalse(cp.spawn_override(s.profile, 0))


class DataChecks(unittest.TestCase):
    def ent(self, key, text, pos, matrix=None, lmin=(0, 0, 0), lmax=(2, 2, 2), spawn=None, switch=None, label=""):
        from tools.mapeditor.gameplay import Marker
        from tools.mapeditor.catalog import Entity
        mk = Marker("x", (), [], text, bsps=(0,), spawn_id=spawn, matrix=matrix, lmin=lmin, lmax=lmax, switch=switch)
        return Entity(key=key, source="gameplay", label=label or key, kind="spawn", model_tag=None, model_name="", position=pos, rotation=(0, 0, 0), bsp=0, bsp_name="a10a", marker=mk)

    def test_near_a_player_start_only_when_closer_than_before(self):
        mover = self.ent("gp:spawn:0", "SPAWN", (30.0, 0.0, 0.0), spawn=0)
        start = self.ent("gp:point:0", "START", (0.0, 0.0, 0.0))
        near = MH.data_checks([mover, start], mover, (4.0, 0.0, 0.0))
        self.assertEqual([c for c, _t in near], ["move_near_start"])
        self.assertIn("(estimate", near[0][1])
        self.assertEqual(MH.data_checks([mover, start], mover, (20.0, 0.0, 0.0)), [])                         # not near enough
        close = self.ent("gp:spawn:0", "SPAWN", (3.0, 0.0, 0.0), spawn=0)
        self.assertEqual(MH.data_checks([close, start], close, (5.0, 0.0, 0.0)), [])                           # it was closer already: nothing got worse

    def test_inside_a_trigger_volume(self):
        mover = self.ent("gp:spawn:0", "SPAWN", (30.0, 0.0, 0.0), spawn=0)
        hall = self.ent("gp:volume:0", "TRIGGER", (1.0, 1.0, 1.0), matrix=np.eye(4), label="hall")
        warp = self.ent("gp:volume:1", "TRIGGER", (1.0, 1.0, 1.0), matrix=np.eye(4), switch=(0, 1), label="warp")      # a BSP switch volume is not a script trigger
        got = MH.data_checks([mover, hall, warp], mover, (1.0, 1.0, 1.0))
        self.assertEqual([c for c, _t in got], ["move_in_volume"])
        self.assertIn("hall", got[0][1])
        self.assertNotIn("warp", got[0][1])
        self.assertEqual(MH.data_checks([mover, hall], mover, (9.0, 9.0, 9.0)), [])

    def test_only_an_ai_spawn_and_every_text_says_estimate(self):
        place = self.ent("pl:x", "SPAWN", (0, 0, 0))
        place.source = "placement"
        self.assertEqual(MH.data_checks([], place, (0, 0, 0)), [])
        for _c, text in MH.check_spot(Flat(), MH.Spot((0.0, 0.0, 3.0), None)) + MH.check_spot(Ramp(60), MH.Spot((5.0, 0.0, 8.66), 8.66)):
            self.assertIn("(estimate", text)


class NavAndRebake(TS.StateCase):
    def setUp(self):
        super().setUp()
        original = self.catalog.gameplay

        def gameplay(bsp=None):
            out = original(bsp)
            for e in out:
                if e.key == "gp:spawn:0":
                    e.marker.baked_offset = self.baked          # what the last bake wrote into runtime_audit.json
            return out
        self.baked = (0.0, 0.0, 0.0)
        self.catalog.gameplay = gameplay

    def codes(self):
        return [i.code for i in self.state.issues() if i.code == "spawn_rebake_needed"]

    def test_a_profile_move_without_a_rebake_says_rebake_needed(self):
        self.cut("level:a10a")
        s = self.state
        self.assertEqual(self.codes(), [])
        s.set_offset(["gp:spawn:0"], 3.0)
        self.assertEqual(self.codes(), ["spawn_rebake_needed"])
        issue = next(i for i in s.issues() if i.code == "spawn_rebake_needed")
        self.assertEqual((issue.severity, issue.keys), (cp.WARNING, ["gp:spawn:0"]))
        self.assertIn("rebake needed", issue.message)
        s.set_offset(["gp:spawn:0"], 0)
        self.assertEqual(self.codes(), [])                                                                    # back to what the package holds

    def test_a_package_baked_with_the_same_offset_is_fine_and_a_reset_after_a_bake_needs_one(self):
        self.baked = (2.0, 0.0, 0.0)
        self.cut("level:a10a")
        s = self.state
        self.assertEqual(self.codes(), ["spawn_rebake_needed"])                                               # the package has +2, the profile none
        s.set_offset(["gp:spawn:0"], 2.0)
        self.assertEqual(self.codes(), [])                                                                    # the profile now says what was baked
        s.set_offset(["gp:spawn:0"], 3.0)
        self.assertEqual(self.codes(), ["spawn_rebake_needed"])

    def test_an_older_bake_without_the_field_reads_as_zero(self):
        self.cut("level:a10a")                                                                                # baked_offset stays (0, 0, 0): the manifest had no `offset`
        self.state.set_offset(["gp:spawn:0"], 1.0)
        self.assertEqual(self.codes(), ["spawn_rebake_needed"])

    def test_the_nav_cell_lookup_is_the_games(self):
        class Leaves:
            def leaf(self, p):
                return -1 if p[2] < 0 else 0 if p[0] < 10 else 1 if p[0] < 20 else 5            # leaf 5 is past the table
        table = np.array([3, -1], np.int16)                                                      # leaf 0 in cluster 3, leaf 1 in none
        self.assertEqual(MH.nav_check(Leaves(), table, (5.0, 0.0, 1.0)), [])
        for p in ((15.0, 0.0, 1.0), (25.0, 0.0, 1.0), (5.0, 0.0, -1.0)):                       # no cluster / leaf past the table / inside solid
            got = MH.nav_check(Leaves(), table, p)
            self.assertEqual([c for c, _t in got], ["move_no_nav"], p)
            self.assertIn("(estimate", got[0][1])
        self.assertEqual(MH.nav_check(Leaves(), None, (15.0, 0.0, 1.0)), [])                    # a legacy map has no table: nothing is said

    def test_the_dcv_leaf_table_reads_like_level_c(self):
        pvs = struct.pack("<4sII", b"DCPV", 3, 1) + struct.pack("<3I", 1, 2, 4)
        table = struct.pack("<4sI", b"DCLF", 4) + struct.pack("<4h", 0, 2, -1, 1)
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "x.dcv"
            path.write_bytes(pvs + table)
            self.assertEqual(MH.leaf_clusters(path).tolist(), [0, 2, -1, 1])
            path.write_bytes(pvs)                                                                 # no DCLF section
            self.assertIsNone(MH.leaf_clusters(path))
            path.write_bytes(b"junk")
            self.assertIsNone(MH.leaf_clusters(path))
            for bad in ((0, 3, -1, 1), (0, 2, -2, 1)):                                           # 3 = the cluster count (past the last), -2 = below -1: the game discards the table
                path.write_bytes(pvs + struct.pack("<4sI", b"DCLF", 4) + struct.pack("<4h", *bad))
                self.assertIsNone(MH.leaf_clusters(path), bad)
            path.write_bytes(struct.pack("<4sII", b"DCPV", 3, 2) + struct.pack("<6I", *range(6)) + table)   # words != (3 + 31) / 32: the whole PVS is dropped
            self.assertIsNone(MH.leaf_clusters(path))
            path.write_bytes(struct.pack("<4sII", b"DCPV", 257, 9) + bytes(257 * 9 * 4) + table)   # more than 256 clusters
            self.assertIsNone(MH.leaf_clusters(path))
            path.write_bytes(pvs + struct.pack("<4sI", b"DCLF", 4) + struct.pack("<4h", 0, 2, -1, 1))
            self.assertEqual(MH.leaf_clusters(path).tolist(), [0, 2, -1, 1])
        self.assertIsNone(MH.leaf_clusters(Path("no_such_file.dcv")))


class AuditsDoNotReadPositions(unittest.TestCase):
    """#320 D2 trace: audit_a30_spawns and aivox read the spawn manifest's counts, encounter / squad names and `named` only, never a spawn position, so a moved start cannot fail them. A change
    that makes either read a position has to revisit the move (this pin)."""
    def test_no_position_in_the_two_tools(self):
        for rel in ("tools/assets/audit_a30_spawns.py", "tools/assets/aivox.py"):
            text = read(rel)
            self.assertNotIn("read_package", text, rel)
            self.assertNotIn('"position"', text, rel)
            self.assertNotIn("spawn_pos", text, rel)


class Wiring(unittest.TestCase):
    def test_menu_slot_and_numbers(self):
        app = read("tools/mapeditor/app.py")
        self.assertIn("Move actor here (to the surface under the cursor)", app)
        self.assertIn("def move_actor_here(self, ray):", app)
        self.assertIn("View {before:,} -> {after:,} triangles (estimate)", app)
        self.assertIn("MH.spot_from_ray(", app)
        self.assertIn("MH.data_checks(s.entities(), e, spot.point)", app)
        self.assertIn("MH.nav_check(coll, MH.leaf_clusters(", app)


if __name__ == "__main__":
    unittest.main()
