"""Work item F (ship presentation and misc gaps): unit_open / unit_close of the dropships, object_set_collideable, the skipped ops that became real
(`ai`, damage_object on the player, object_teleport of (player1)), and the finding on the opening's skip.

* The baker: bake_vehicle names the unit seat's opening / closing clips (seat animation slots 27 / 28, units/units.h), the DCVH type row carries them in the two bytes that were pad.
* The compiler: unit_open / unit_close of a simulated vehicle are CAMP_VEH_DOOR, object_set_collideable CAMP_VEH_COLLIDEABLE, `ai` AI_OP_ACTIVE, damage_object CAMP_PLAYER_DAMAGE,
  (player1) teleports are single-player no-ops; on the real a30 every one of the 34 + 11 + 3 + 4 + 3 nodes is compiled and none is a skip any more.
* The runtime: tests/ship_door_test.c (the door state machine and the pose fields on the real a30 files), tests/ai_test.c (AI_OP_ACTIVE), tests/campaign_test.c (validation) and the
  source rules for src/level.c (it cannot be built on the host).
Nothing here writes outside a temporary directory; assets_build is only read.
"""
import json
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import types
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tests"))
from tests import invader_defs   # the invader schema: skipped, named, when the definitions are absent (no KeyError)
INVADER = invader_defs.present()
if INVADER:
    import convert_anims as ca   # noqa: E402
else:
    ca = None
import convert_campaign as cc  # noqa: E402
if INVADER:
    import export_vehicles as ev   # noqa: E402
else:
    ev = None
from test_vehicle_scripts import hs_nodes  # noqa: E402

CC = shutil.which(os.environ.get("CC", "gcc"))
A30 = ROOT / "assets_build" / "a30"
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")
VEHICLE_C = (ROOT / "src/vehicle.c").read_text(encoding="utf-8", errors="replace")
AI_C = (ROOT / "src/ai.c").read_text(encoding="utf-8", errors="replace")

SHIP, WARTHOG, GROUP = ("ref", 36, 0), ("ref", 36, 1), ("ref", 36, 2)
TAG = ("ref", 26, 77)
INVENTORY = {
    "globals": [], "trigger volumes": [{"name": f"v{i}"} for i in range(5)], "scripts": [], "cutscene flags": [{"name": f"f{i}"} for i in range(5)],
    "object names": [{"name": "ship", "object type": "vehicle"}, {"name": "jeep", "object type": "vehicle"}, {"name": "pelican", "object type": "vehicle"}],
    "vehicles": [{"name": 0, "type": 0}, {"name": 1, "type": 1}, {"name": 2, "type": 2}],
    "vehicle palette": [{"name": {"path": "vehicles\\c_dropship\\c_dropship"}}, {"name": {"path": "vehicles\\warthog\\warthog"}},
                        {"name": {"path": "vehicles\\pelican\\pelican"}}],
}
MODULE = types.SimpleNamespace(NAME="t", threads=lambda inventory, scripts: (), SKIPPED_STATICS={}, MOVIES=(), SIMULATED_VEHICLES=("c_dropship", "warthog"),
                               SEAT_LABELS={"c_dropship": ("CD-passengerL01",), "warthog": ("W-driver",)})
SHOCK = {"only_shields": False, "damage": 50.0, "lower": 30.0, "player_modifiers": [1.0, 1.0], "flash_type": "lighten", "fade": "linear", "intensity": 1.0, "color": [0.0, 1.0, 1.0, 0.0],
         "duration": 1.0, "low": (0.5, 0.5, "linear"), "high": (0.5, 0.25, "linear"), "sound": cc.NONE}


class Antr(dict):
    pass


class Anim:
    def __init__(self, name, frames):
        self.name, self.frames, self.data = name, frames, True


@unittest.skipUnless(INVADER, invader_defs.REASON)
class BakeTests(unittest.TestCase):
    def antr(self, seats, slots_open=3, slots_close=1):
        slots = [{"animation": -1} for _ in range(30)]
        slots[27] = {"animation": slots_open}
        slots[28] = {"animation": slots_close}
        return {"vehicles": [], "units": [{"label": seats, "animations": slots}]}

    def test_the_unit_seat_slots_27_and_28_are_the_door_clips(self):
        """units/units.h _unit_seat_animation_opening = 27 and _closing = 28; units.c :10656-:10661 picks them for the opening / closing state."""
        from opence_path import opence_file
        header = opence_file("units/units.h")   # None: OPENCE_SOURCE unset or missing (the constants below are still checked)
        if header is not None:
            text = header.read_text(encoding="latin-1")
            body = re.search(r"_unit_seat_animation_airborne_dead = 0,(.*?)NUMBER_OF_UNIT_SEAT_ANIMATIONS", text, re.S).group(1)
            names = ["_unit_seat_animation_airborne_dead"] + [n.strip().rstrip(",") for n in body.split("\n") if n.strip().startswith("_unit_seat_animation")]
            self.assertEqual(27, names.index("_unit_seat_animation_opening"))
            self.assertEqual(28, names.index("_unit_seat_animation_closing"))
        self.assertEqual((27, 28), (ca.SEAT_OPENING, ca.SEAT_CLOSING))

    def test_bake_vehicle_reports_the_door_clips_as_dcn2_index_plus_one(self):
        anims = [Anim("idle", 2), Anim("stand closing", 14), Anim("stand hovering", 200), Anim("stand opening", 14)]
        index = ca.usable_index(anims)
        _, info = ca.bake_vehicle(self.antr("stand"), anims, index)
        self.assertEqual((4, 2, [14, 14]), (info["door_open"], info["door_close"], info["door_frames"]))
        _, info = ca.bake_vehicle(self.antr("Stand"), anims, index)       # the label compares without case (unit_set_or_test_seat_and_weapon_label)
        self.assertEqual((4, 2), (info["door_open"], info["door_close"]))
        _, info = ca.bake_vehicle(self.antr("crouch"), anims, index)      # a seat that is not `stand`: not what a vehicle with no driver uses
        self.assertEqual((0, 0), (info["door_open"], info["door_close"]))
        _, info = ca.bake_vehicle({"vehicles": []}, anims, index)          # no unit seats at all (a synthetic graph): no clips, no crash
        self.assertEqual((0, 0), (info["door_open"], info["door_close"]))
        gone = [Anim("idle", 2), Anim("stand closing", 14), Anim("stand hovering", 200), Anim("stand opening", 14)]
        gone[3].data = None                                                # a clip with no data is not baked: the slot has no clip
        _, info = ca.bake_vehicle(self.antr("stand"), gone, ca.usable_index(gone))
        self.assertEqual((0, 2), (info["door_open"], info["door_close"]))

    def test_the_dcvh_type_row_carries_the_clips_in_what_was_pad(self):
        self.assertEqual(244, ev.TYPE.size)   # DCVH v2 (CE fidelity F): the body / AI tail after lod_cutoff
        t = dict(json.loads((ROOT / "tests/fixtures/vehicles_warthog_model.json").read_text())["types"][0], vehicle_type=3, type_flags=1, door_open=4, door_close=2)
        raw = ev.TYPE.pack(*ev._type_row(t))
        self.assertEqual((3, 1, 4, 2), struct.unpack_from("<BBBB", raw, 20))   # vehicle_type, type_flags, door_open, door_close at byte 20
        back = ev._type_from(ev.TYPE.unpack(raw))
        self.assertEqual((3, 1, 4, 2), (back["vehicle_type"], back["type_flags"], back["door_open"], back["door_close"]))
        for key in ("first_point", "point_count", "steering_clip", "ground_speed_clip", "steer_frames", "marker_engine", "icon_text"):
            self.assertEqual(t[key], back[key], key)                            # everything behind the two bytes still reads from the same place
        self.assertEqual(tuple(t["lod_cutoff"]), tuple(round(x, 3) for x in back["lod_cutoff"]))
        old = dict(t)
        del old["door_open"], old["door_close"]                              # a model dict from before work item F packs the two bytes as 0 (no clip)
        self.assertEqual((0, 0), struct.unpack_from("<BB", ev.TYPE.pack(*ev._type_row(old)), 22))

    @unittest.skipUnless((A30 / "vehicles.json").exists(), "assets_build/a30 not built")
    def test_the_real_a30_types(self):
        types_ = {t["path"].split("\\")[-1]: t for t in json.loads((A30 / "vehicles.json").read_text())["model"]["types"]}
        self.assertEqual((4, 2), (types_["c_dropship"]["door_open"], types_["c_dropship"]["door_close"]))   # 'stand opening' (DCN2 3), 'stand closing' (DCN2 1)
        self.assertEqual((2, 1), (types_["banshee"]["door_open"], types_["banshee"]["door_close"]))         # the canopy (no a30 script plays it)
        for name in ("warthog", "pelican", "lifepod_entry", "lifepod"):
            self.assertEqual((0, 0), (types_[name]["door_open"], types_[name]["door_close"]), name)
        rep = {t["path"].split("\\")[-1]: t["vehicle"] for t in json.loads((A30 / "vehicles.json").read_text())["report"]["types"]}
        self.assertEqual([14, 14], rep["c_dropship"]["door_frames"])


@unittest.skipUnless(INVADER, invader_defs.REASON)
class CompilerTests(unittest.TestCase):
    def compiler(self, *statements, strict=False, module=MODULE, damage=SHOCK):
        nodes, data = hs_nodes(*statements)
        c = cc.Compiler(INVENTORY, {"nodes": nodes, "expressions": []}, strict=strict, module=module, damage_info=lambda tag: damage)
        c.owner = "t"
        for d in data: c.statement(d)
        return c

    def events(self, c, kind):
        return [tuple(r[2:5]) for r in c.code if r[0] == cc.OPS["event"] and r[1] == cc.EVENT[kind]]

    def test_numbers_are_the_headers(self):
        header = (ROOT / "src/campaign.h").read_text(encoding="utf-8", errors="replace")
        self.assertIn("CAMP_VEH_DOOR = 16", header)
        self.assertIn("CAMP_VEH_COLLIDEABLE = 17", header)
        self.assertEqual({"door": 16, "collideable": 17}, {k: cc.VEH_OPS[k] for k in ("door", "collideable")})
        enum = re.search(r"enum \{ (CAMP_PLAYER_INPUT.*?)\};", header, re.S).group(1)
        names = [n.strip() for n in enum.split(",")]
        self.assertEqual(cc.PLAYER_AUX["damage"], names.index("CAMP_PLAYER_DAMAGE"))
        ai_h = (ROOT / "src/ai.h").read_text(encoding="utf-8", errors="replace")
        ops = re.search(r"enum \{ (AI_OP_MAGIC_SEE.*?)AI_OP_COUNT \}", ai_h, re.S).group(1)
        ops = [n.strip().split(" ")[0] for n in re.sub(r"/\*.*?\*/", "", ops, flags=re.S).split(",") if n.strip()]
        self.assertEqual(cc.AI_OPS["ai_active"], ops.index("AI_OP_ACTIVE"))

    def test_unit_open_and_close_of_a_simulated_ship_are_door_events(self):
        c = self.compiler(["unit_close", SHIP], ["unit_open", SHIP], ["unit_open", WARTHOG])
        self.assertEqual([(0, 16 | 0 << 8, 0.0), (1, 16 | 0 << 8, 0.0), (1, 16 | 1 << 8, 0.0)], self.events(c, "vehicle"))
        self.assertEqual([], c.skips)
        self.assertEqual(3, len([a for a in c.audit if "unit_open/unit_close" in a["adaptation"]]))

    def test_a_vehicle_the_runtime_does_not_simulate_keeps_the_staging_note(self):
        c = self.compiler(["unit_open", GROUP])                    # object 2 is a Pelican, not in SIMULATED_VEHICLES here
        self.assertEqual(([], []), (self.events(c, "vehicle"), c.skips))
        none = types.SimpleNamespace(NAME="t", threads=lambda inventory, scripts: (), SKIPPED_STATICS={}, MOVIES=())   # a10's shape: no SIMULATED_VEHICLES at all
        c = self.compiler(["unit_open", SHIP], ["object_set_collideable", SHIP, False], module=none)
        self.assertEqual([], self.events(c, "vehicle"))

    def test_object_set_collideable(self):
        c = self.compiler(["object_set_collideable", SHIP, False], ["object_set_collideable", SHIP, True])
        self.assertEqual([(0, 17, 0.0), (1, 17, 0.0)], self.events(c, "vehicle"))
        self.assertEqual([], c.skips)
        c = self.compiler(["object_set_collideable", GROUP, False])        # not a simulated vehicle: skipped and logged, never silent
        self.assertEqual(([], ["object_set_collideable"]), (self.events(c, "vehicle"), [s["op"] for s in c.skips]))
        with self.assertRaises(ValueError): self.compiler(["object_set_collideable", GROUP, False], strict=True)

    def test_ai_on_and_off(self):
        c = self.compiler(["ai", False], ["ai", True])
        self.assertEqual([(0, 0, 21.0), (0, 1, 21.0)], self.events(c, "ai"))
        self.assertEqual(cc.AI_OPS["ai_active"], 21)

    def test_teleport_of_player1_is_a_single_player_no_op(self):
        c = self.compiler(["object_teleport", ["player1"], ("ref", 12, 3)], ["object_teleport", ["player0"], ("ref", 12, 3)])
        self.assertEqual([(3, 0, 0.0)], self.events(c, "teleport"))        # only player0's
        self.assertEqual([], c.skips)
        c = self.compiler(["object_teleport", GROUP, ("ref", 12, 3)])      # any other object is still not teleportable here
        self.assertEqual(([], ["object_teleport"]), (self.events(c, "teleport"), [s["op"] for s in c.skips]))

    def test_damage_object_on_the_player(self):
        """damage.c :1458: the amount is random_range(lower, upper); the compiler passes the bounds (lower as float bits) and the effect's flash, vibration and sound."""
        c = self.compiler(["damage_object", TAG, ["player0"]])
        player = self.events(c, "player")
        bits = struct.unpack("<I", struct.pack("<f", 30.0))[0]
        self.assertEqual((bits, 7, 50.0), player[0])
        self.assertEqual(cc.PLAYER_AUX["damage"], 7)
        self.assertEqual([(15, 6, 0.5), (8 | 1 << 16, 6, 0.5)], [(a, b, v) for a, b, v in player[1:]])   # low motor 0.5 s = 15 ticks, high motor 0.25 s = 8 ticks (7.5 rounded)
        self.assertEqual(1, len(self.events(c, "screen")))
        self.assertEqual([], c.skips)
        c = self.compiler(["damage_object", TAG, ["player1"]])
        self.assertEqual(([], []), (self.events(c, "player"), c.skips))
        for bad in (dict(SHOCK, damage=0.0), dict(SHOCK, flash_type="darken")):
            c = self.compiler(["damage_object", TAG, ["player0"]], damage=bad)
            self.assertEqual(([], ["damage_object"]), (self.events(c, "player"), [s["op"] for s in c.skips]), bad)   # a number the runtime would get wrong is a skip
        f32 = lambda v: struct.unpack("<I", struct.pack("<f", v))[0]
        # shield / armor rows (player_modifiers = armor, shield): a damage_scale event first (shield scale as float bits, armor scale), then the damage event and the effect (damage.c material rows)
        c = self.compiler(["damage_object", TAG, ["player0"]], damage=dict(SHOCK, player_modifiers=[1.0, 0.5]))
        player = self.events(c, "player")
        self.assertEqual(([(f32(0.5), 15, 1.0), (bits, 7, 50.0)], []), (player[:2], c.skips))
        self.assertEqual(cc.PLAYER_AUX["damage_scale"], 15)
        # only-hurts-shields (damage flag bit 6, c40's pulse): scale rows kept for the shield, armor scale 0.0
        c = self.compiler(["damage_object", TAG, ["player0"]], damage=dict(SHOCK, only_shields=True))
        player = self.events(c, "player")
        self.assertEqual(([(f32(1.0), 15, 0.0), (bits, 7, 50.0)], []), (player[:2], c.skips))
        c = self.compiler(["damage_object", TAG, GROUP])
        self.assertEqual(["damage_object"], [s["op"] for s in c.skips])

    def test_a_skippable_body_compiles_the_real_window(self):
        """OpenCE's static script cinematic_skip_start is (begin (cinematic_skip_start_internal) (game_save_totally_unsafe) (sleep_until (not (game_saving)) 1) (not (game_reverted)))."""
        module = types.SimpleNamespace(NAME="t", threads=lambda inventory, scripts: (), SKIPPED_STATICS={}, MOVIES=(), SIMULATED_VEHICLES=("c_dropship",), SKIPPABLE_BODIES=("cutscene_intro",))
        c = self.compiler(["if", ["cinematic_skip_start"], ["cutscene_intro"]], ["cinematic_skip_stop"], module=module)
        ops = [r[0] for r in c.code]
        o = cc.OPS
        self.assertEqual([o["event"], o["event"], o["wait"], o["branch"], o["jump"], o["event"]], ops)   # the body (an unknown static here) is skipped and logged between branch and jump
        self.assertEqual([(1, 3, 0.0), (0, 3, 0.0)], self.events(c, "camera"))                           # CAMP_CAMERA_SKIP open, then close
        self.assertEqual([(0, 2, 0.0)], self.events(c, "checkpoint"))                                    # game_save_totally_unsafe
        names = {i: n for n, i in cc.PRED.items()}
        wait = next(r for r in c.code if r[0] == o["wait"])
        self.assertEqual(["saving", "not"], [names[p[0]] for p in c.pred[wait[1]:wait[1] + wait[2]]])    # (not (game_saving))
        self.assertEqual(1, wait[3])                                                                      # polled every tick
        self.assertEqual(-1.0, wait[4])                                                                   # no timeout
        branch = next(r for r in c.code if r[0] == o["branch"])
        self.assertEqual(["reverted", "not"], [names[p[0]] for p in c.pred[branch[1]:branch[1] + branch[2]]])   # (not (game_reverted)): a revert skips the body
        self.assertEqual(["cutscene_intro"], [s["op"] for s in c.skips])
        # a module that does not list the body keeps the approximated-true predicate and emits no window (a10, the three extraction bodies)
        plain = types.SimpleNamespace(NAME="t", threads=lambda inventory, scripts: (), SKIPPED_STATICS={}, MOVIES=(), SIMULATED_VEHICLES=("c_dropship",))
        c = self.compiler(["if", ["cinematic_skip_start"], ["cutscene_intro"]], ["cinematic_skip_stop"], module=plain)
        self.assertEqual(([], []), (self.events(c, "camera"), self.events(c, "checkpoint")))
        self.assertNotIn(o["wait"], [r[0] for r in c.code])
        c = self.compiler(["if", ["cinematic_skip_start"], ["mission_extraction_cliff_skip"]], module=module)   # another body of the same module: not skippable
        self.assertEqual([], self.events(c, "camera"))

    def test_damage_new_is_unchanged(self):
        """the flash / vibration / sound part moved into a helper shared with damage_object: a10's one use must emit the same events"""
        silent = dict(SHOCK, damage=0.0)
        nodes, data = hs_nodes(["damage_new", TAG, ("ref", 12, 1)])
        c = cc.Compiler(INVENTORY, {"nodes": nodes, "expressions": []}, strict=False, module=MODULE, damage_info=lambda tag: silent)
        c.owner = "t"
        c.statement(data[0])
        self.assertEqual(1, len(self.events(c, "screen")))
        self.assertEqual([(15, 6, 0.5), (8 | 1 << 16, 6, 0.5)], self.events(c, "player"))


@unittest.skipUnless((A30 / "campaign/inventory.json").exists() and (A30 / "tags.pak").exists(), "assets_build/a30 not built")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class RealA30Tests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        import campaign_maps
        cls.module = campaign_maps.load("a30")
        cls.report = {}
        cc.package(A30, None, cls.module, dry_run=True, report=cls.report)
        cls.comp = cls.report["compiler"]

    def events(self, kind):
        return [tuple(r[2:5]) for r in self.comp.code if r[0] == cc.OPS["event"] and r[1] == cc.EVENT[kind]]

    def test_every_ship_door_is_compiled(self):
        doors = [e for e in self.events("vehicle") if e[1] & 255 == 16]
        self.assertEqual(34, len(doors))                                     # 11 unit_open + 23 unit_close, all on c_dropship
        self.assertEqual(11, sum(1 for e in doors if e[0] == 1))
        self.assertEqual(11, len([e for e in self.events("vehicle") if e[1] & 255 == 17]))
        self.assertTrue(all(e[0] == 0 for e in self.events("vehicle") if e[1] & 255 == 17))   # a30 only ever switches collisions OFF, after the ship has unloaded and flown away

    def test_the_opening_and_the_extractions_are_real_skip_windows(self):
        camera = self.events("camera")
        skips = [e for e in camera if e[1] == 3]
        self.assertEqual(4, len([e for e in skips if e[0] == 1]))                      # four windows: mission_a30's cutscene_intro and the three extraction bodies (docs/archive/campaign/CUTSCENE_CENSUS.md C1)
        self.assertEqual(4, len([e for e in skips if e[0] == 0]))                      # and the four cinematic_skip_stop that close them
        mission = next(t for t in self.comp.tracks if t[3] == "mission_a30")
        start, length = mission[0], mission[1]
        body = self.comp.code[start:start + length]
        opening = [r for r in body if r[0] == cc.OPS["event"] and r[1] == cc.EVENT["camera"] and r[3] == 3 and r[2] == 1]
        self.assertEqual(1, len(opening))
        checkpoint = [r for r in body if r[0] == cc.OPS["event"] and r[1] == cc.EVENT["checkpoint"] and r[3] == 2]
        self.assertEqual(1, len(checkpoint))                                           # game_save_totally_unsafe, right after the window opened
        names = {i: n for n, i in cc.PRED.items()}
        revert_tests = [r for r in body if r[0] == cc.OPS["branch"] and [names[p[0]] for p in self.comp.pred[r[1]:r[1] + r[2]]] == ["reverted", "not"]]
        self.assertEqual(1, len(revert_tests))
        for script in ("mission_extraction_cliff", "mission_extraction_rubble", "mission_extraction_river"):
            track = next(t for t in self.comp.tracks if t[3] == script)
            rows = self.comp.code[track[0]:track[0] + track[1]]
            window = [i for i, r in enumerate(rows) if r[0] == cc.OPS["event"] and r[1] == cc.EVENT["camera"] and r[3] == 3 and r[2] == 1]
            save = [i for i, r in enumerate(rows) if r[0] == cc.OPS["event"] and r[1] == cc.EVENT["checkpoint"] and r[3] == 2]
            stop = [i for i, r in enumerate(rows) if r[0] == cc.OPS["event"] and r[1] == cc.EVENT["camera"] and r[3] == 3 and r[2] == 0]
            wins = [i for i, r in enumerate(rows) if r[0] == cc.OPS["event"] and r[1] == cc.EVENT["win"]]
            self.assertEqual(1, len(window), script)                                    # the window opens ...
            self.assertEqual(1, len(save), script)                                      # ... the game saves (the save the skip reverts to) ...
            revert = [i for i, r in enumerate(rows) if r[0] == cc.OPS["branch"] and [names[p[0]] for p in self.comp.pred[r[1]:r[1] + r[2]]] == ["reverted", "not"]]
            self.assertEqual(1, len(revert), script)                                    # ... a revert skips the body ...
            self.assertEqual(1, len(stop), script)                                      # ... the window closes ...
            self.assertEqual(1, len(wins), script)                                      # ... and game_won ends the map either way
            self.assertTrue(window[0] < save[0] < revert[0] < stop[0] < wins[0], script)

    def test_the_ai_switch_damage_and_teleports(self):
        ai = [e for e in self.events("ai") if e[2] == 21.0]
        self.assertEqual([0, 1, 0, 0, 0], [e[1] for e in ai])           # the cave bridge scene switches the AI off and back on (C3), the three extraction cutscenes off, nobody switches it on again
        hurt = [e for e in self.events("player") if e[1] == 7]
        self.assertEqual(2, len(hurt))                                       # (player0) in beam_emitter_killer_1 and _2; the (player1) ones are single-player no-ops
        for lower_bits, _, upper in hurt:
            self.assertEqual((30.0, 50.0), (struct.unpack("<f", struct.pack("<I", lower_bits))[0], upper))   # effects\damage effects\shock explosion
        skipped = {s["op"] for s in self.comp.skips}
        for op in ("object_set_collideable", "ai", "damage_object", "object_teleport"):
            self.assertNotIn(op, skipped, op)
        self.assertEqual(6, len(self.comp.skips))   # C3: cutscene_bridge is a baked scene, 8 -> 7. 12 -> 11: cinematic_set_near_clip_distance is real (CE fidelity A5); 11 -> 8: the Chief's seat, first person camera and aim recording (CE fidelity A2)

    def test_the_door_clips_are_in_the_graph_the_runtime_loads(self):
        types_ = json.loads((A30 / "vehicles.json").read_text())["model"]["types"]
        ship = next(t for t in types_ if t["path"].endswith("c_dropship"))
        self.assertGreater(ship["door_open"], 0)
        self.assertGreater(ship["door_close"], 0)


@unittest.skipUnless(CC, "host compiler unavailable")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class HostTests(unittest.TestCase):
    BASE = ["-std=gnu17", "-O2", "-Wall", "-Wextra", "-I" + str(ROOT / "src"), "-I" + str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include")]

    def build(self, directory, name, sources, flags=()):
        exe = Path(directory) / name
        subprocess.run([CC, *self.BASE, *flags, *[str(ROOT / s) for s in sources], "-lm", "-o", str(exe)], check=True, capture_output=True, text=True)
        return exe

    @unittest.skipUnless((A30 / "vehicles.bin").exists() and (A30 / "anims.pak").exists(), "assets_build/a30 not built")
    def test_ship_door_state_machine_and_pose(self):
        for label, flags in (("strict", []), ("fast", ["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"])):
            with tempfile.TemporaryDirectory() as directory:
                exe = self.build(directory, "ship_door_test.exe", ["tests/ship_door_test.c", "src/anim.c", "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"], flags)
                run = subprocess.run([str(exe), str(A30)], capture_output=True, text=True)
                self.assertEqual(0, run.returncode, label + run.stdout + run.stderr)
                self.assertIn("0 failures", run.stdout)

    @unittest.skipUnless((A30 / "campaign/a30.dccp").exists(), "a30 package not built")
    def test_skip_route_on_the_compiled_package(self):
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "skip_route_test.exe"
            build = subprocess.run([CC, "-std=gnu17", "-O2", "-ffast-math", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-Dmemalign(a,n)=malloc(n)", "-I", str(ROOT / "src"),
                                    "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/skip_route_test.c"), str(ROOT / "src/campaign.c"), "-lm", "-o", str(exe)],
                                   capture_output=True, text=True)
            self.assertEqual(0, build.returncode, build.stderr)
            run = subprocess.run([str(exe), str(A30 / "campaign/a30.dccp")], capture_output=True, text=True)
            self.assertEqual(0, run.returncode, run.stdout + run.stderr)
            self.assertIn("skip route: passed", run.stdout)
            self.assertIn("watched:", run.stdout)
            self.assertIn("skipped:", run.stdout)

    def test_vehicle_c_stays_clean_on_the_dc_flags(self):
        for flags in ([], ["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"]):
            with tempfile.TemporaryDirectory() as directory:
                subprocess.run([CC, *self.BASE, "-Werror", *flags, "-c", str(ROOT / "src/vehicle.c"), "-o", str(Path(directory) / "v.o")], check=True, capture_output=True, text=True)
                subprocess.run([CC, *self.BASE, "-Werror", *flags, "-c", str(ROOT / "src/ai.c"), "-o", str(Path(directory) / "a.o")], check=True, capture_output=True, text=True)
                subprocess.run([CC, *self.BASE, "-Werror", *flags, "-c", str(ROOT / "src/anim.c"), "-o", str(Path(directory) / "n.o")], check=True, capture_output=True, text=True)


@unittest.skipUnless(INVADER, invader_defs.REASON)
class SourceRuleTests(unittest.TestCase):
    """src/level.c cannot be built on the host (no KOS): the glue is pinned by reading it."""

    def test_level_runs_the_new_ops(self):
        self.assertRegex(LEVEL, r"if \(op == CAMP_VEH_DOOR\) \{ vehicle_door\(&vehicles, vi, e->arg != 0\); return; \}")
        self.assertRegex(LEVEL, r"if \(op == CAMP_VEH_COLLIDEABLE\) \{ vehicle_set_collideable\(&vehicles, vi, e->arg != 0\); return; \}")
        self.assertIn("case CAMP_PLAYER_DAMAGE: player_script_damage(e->arg,e->value);break;", LEVEL)
        body = re.search(r"static void player_script_damage\(uint32_t lower_bits, float upper\) \{(.*?)\n\}", LEVEL, re.S).group(1)
        self.assertIn("gameplay_damage_player(&gameplay,amount,&combat_world)", body)
        self.assertIn("shz_lerpf(lower,upper,gameplay_random01())", body)   # SH4ZAM, not a hand written lerp
        self.assertIn("gameplay.player.dead", body)
        self.assertLess(LEVEL.index("static const gameplay_world_t combat_world="), LEVEL.index("static void player_script_damage(uint32_t lower_bits, float upper) {"))
        self.assertLess(LEVEL.index("static void player_script_damage(uint32_t lower_bits, float upper);"), LEVEL.index("static void apply_player_event("))

    def test_pose_vehicle_applies_the_door_clip_before_the_overlays(self):
        body = re.search(r"static void pose_vehicle\(.*?\n\}", LEVEL, re.S).group(0)
        door = body.index("anim_orient_state(set, vp->door_clip")
        self.assertLess(body.index("anim_orient_bind("), door)                      # the default orientations first (no base animation), the door's base clip replaces them
        self.assertLess(door, body.index("anim_orient_overlay_continuous"))         # overlays (steering, wheels, suspension) go on top, as in OpenCE
        self.assertIn("vp->door_clip >= 0", body)

    def test_the_door_ticks_with_the_kinematic_pass(self):
        pass_ = re.search(r"static void kinematic_pass\([^;]*?\) \{.*?\n\}", VEHICLE_C, re.S).group(0)
        self.assertIn("v->door_state && v->door_tick < 65535u) v->door_tick++", pass_)

    def test_the_skip_wiring_in_level_c(self):
        marker = "int start_edge = cin.start && !previous_start;"
        frame = LEVEL[LEVEL.index(marker) - 1200:LEVEL.index(marker)]
        self.assertIn("controls_ui_edges(&cin,&campaign_ui_previous)", frame)   # the menus' accept: controls_ui.h, shared with the menus (pad A, Enter, Space)
        ui = (ROOT / "src/controls_ui.h").read_text(encoding="utf-8")
        self.assertIn("(in->pad & (1u << PAD_A))", ui)
        self.assertIn("(in->keys[KEY_ENTER >> 3] & (1u << (KEY_ENTER & 7)))", ui)
        self.assertIn("(in->keys[KEY_SPACE >> 3] & (1u << (KEY_SPACE & 7)))", ui)
        self.assertIn("const unsigned edges = held & ~*previous;", ui)   # an edge: a button held through the title screen does not skip
        self.assertIn("const int accept_edge=(ui_edges&CONTROLS_UI_ACCEPT)!=0;", frame)
        self.assertIn("accept_edge && skip_window && skip_saved && checkpoint_valid && !gameplay.player.dead", frame)
        self.assertIn("goto resident_revert;paused=5;break; }", frame)                                     # the death revert's path
        self.assertIn("else if(e.aux==CAMP_CAMERA_SKIP) { skip_window=(uint8_t)(e.arg!=0);skip_saved=0;campaign.reverted=0; }", LEVEL)
        self.assertIn("if(skip_window) skip_saved=1;", LEVEL)
        self.assertIn("campaign.saving=autosave.saving || autosave.completed;", LEVEL)   # game_saving holds until the write, so the saved thread waits at the wait
        self.assertIn("campaign.reverted=1;", LEVEL)
        self.assertIn("campaign_ui_previous=CONTROLS_UI_ALL;   /* suppress held accept AND back from the help screen */", LEVEL)   # after the help screen: the accept that closed it is still held, not a fresh press
        self.assertIn("campaign_ui_previous=CONTROLS_UI_ALL;   /* suppress held accept AND back from the pause menu */", LEVEL)   # and after the pause menu
        self.assertIn("checkpoint_valid=0;skip_window=skip_saved=0;", LEVEL)   # a new game or a map reset starts with no window

    def test_ai_update_freezes_when_inactive(self):
        head = re.search(r"void ai_update\(.*?\n    uint32_t phase", AI_C, re.S).group(0)
        self.assertIn("if (s->inactive)", head)
        self.assertIn("GP_AI_BRAINDEAD", head)
        self.assertIn("return;" + chr(10) + "    }", head)                                      # and it returns before the squads, the following and the actors run


if __name__ == "__main__":
    unittest.main()
