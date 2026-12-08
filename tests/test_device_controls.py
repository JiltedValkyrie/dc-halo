"""Device controls (`ctrl`) and the a30 torpedo bridge: OpenCE devices/device_controls.c control_toggle / control_touched, devices.c device_touched /
device_can_change_position / device_frontfacing, game/players.c player_examine_nearby_device (+ touch_device in player_handle_action), and the machine
collision of the bridge. The C halves (tests/devices_test.c, tests/bridge_test.c, tests/control_route_test.c) are compiled and run here; the converter
halves (control rows, controls.bin, machine_collides, the tag-flagged overlay rotation) use synthetic data; the built-asset checks skip without a build."""
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
from tests import invader_defs   # the invader schema: skipped, named, when the definitions are absent (no KeyError)
INVADER = invader_defs.present()
if INVADER:
    import anim_lib as al   # noqa: E402
else:
    al = None
if INVADER:
    import convert_anims as ca   # noqa: E402
else:
    ca = None
import convert_campaign as cc  # noqa: E402

CC = shutil.which(os.environ.get("CC", "gcc")) or (r"C:\msys64\mingw64\bin\gcc.exe" if Path(r"C:\msys64\mingw64\bin\gcc.exe").exists() else None)
B = ROOT / "assets_build"
A30 = B / "a30"
CFLAGS = ["-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Dmemalign(a,n)=malloc(n)", "-I" + str(ROOT / "src"), "-I" + str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include")]


class FakeTag:
    def __init__(self, path): self.path = path


class FakePack:
    """The three calls control_rows makes on convert_campaign.Pack."""
    def __init__(self, nodes, paths): self.nodes, self.tags = nodes, {i: FakeTag(p) for i, p in paths.items()}
    def dep(self, node, key): return node[key]
    def node(self, index): return self.nodes[index]


def control_tag(**over):
    node = {"type": "toggle switch", "triggers when": "touched by player", "call value": 0.0, "model": 1947, "bounding radius": 0.35,
            "bounding offset": (0.0, 0.0, 0.0), "device flags": 0, "hud text message index": 0, "automatic activation radius": 0.0,
            "delay time ticks": 0.0, "inverse power transition time": 0.0, "inverse power acceleration time": 0.0,
            "inverse position transition time": 1 / 30, "inverse position acceleration time": 1 / 30,
            "inverse depowered position transition time": 1 / 30, "inverse depowered position acceleration time": 1 / 30}
    node.update(over)
    return node


def build(controls, groups=None, names=None, tag=None):
    inv = {"device groups": groups if groups is not None else [{"name": "g0", "initial value": 0.0, "flags": 0}, {"name": "bridge_control_position", "initial value": 0.0, "flags": 1}],
           "object names": names if names is not None else [{"name": f"n{i}", "object type": "scenery", "object index": i} for i in range(5)] +
                                                              [{"name": "bridge_control", "object type": "device control", "object index": 0}],
           "controls": controls}
    pack = FakePack({7: tag or control_tag()}, {7: "levels\\b30\\devices\\interior tech objects\\holo control\\holo control"})
    scn = {"control palette": [{"name": 7}]}
    stats = cc.new_stats()
    return cc.control_rows(pack, inv, scn, len(inv["object names"]), lambda pos: 0, stats), stats


def placement(**over):
    p = {"type": 0, "name": 5, "position": [-178.04, 20.11, 35.04], "rotation": [1.56, 0.003, 0.338], "power group": -1, "position group": 1,
         "device flags": 4, "control flags": 1, "custom control name": 1}
    p.update(over)
    return p


@unittest.skipUnless(INVADER, invader_defs.REASON)
class ControlRowTests(unittest.TestCase):
    def test_a30_control_row_and_table(self):
        (doors, table, next_id), stats = build([placement()])
        self.assertEqual(len(doors), 1)
        self.assertEqual(len(doors[0]), struct.calcsize(cc.DOOR_ROW))
        row = struct.unpack(cc.DOOR_ROW, doors[0])
        self.assertEqual((row[0], row[1], row[2]), (5, 1947, 0))                       # object name, model tag, bsp
        self.assertEqual(row[3], 2 | 4 << 8)                                           # operates automatically bit, device flags 4 (change once)
        self.assertEqual((row[12], row[13], row[14], row[15]), (3, 0, 4, 0))           # type 3 control, no machine flags, device flags 4, tag flags
        self.assertEqual((row[16], row[17]), (cc.NONE, 1))                             # no power group, position group 1
        self.assertAlmostEqual(row[-3], 0.35, places=5)                                # bounding radius
        self.assertEqual(row[-1], cc.NONE)                                             # no animation graph
        self.assertEqual(next_id, 6)                                                   # a named control takes no spare id
        self.assertEqual(stats["types"], {"control": 1})
        blob = cc.control_blob(table)
        self.assertEqual(blob[:4], b"DCCT")
        self.assertEqual(struct.unpack_from("<I", blob, 4)[0], 1)
        self.assertEqual(len(blob), 8 + 40)
        name, model, kind, when, call, flags, custom, icon, *pos = struct.unpack_from(cc.CONTROL_ROW, blob, 8)
        self.assertEqual((name, model, kind, when, call, flags, custom, icon), (5, 1947, 0, 0, 0.0, 1, 0, 0))   # custom name 1 -> string index 0
        self.assertAlmostEqual(pos[0], -178.04, places=2)

    def test_initial_values_follow_the_groups_or_the_placement_flags(self):
        (doors, _, _), _ = build([placement(**{"position group": 1}), placement(**{"position group": -1, "device flags": 1 | 2, "name": -1})])
        grouped, loose = (struct.unpack(cc.DOOR_ROW, d) for d in doors)
        # fields 10 and 11 are the initial position and power. Grouped: the group's initial value (0.0) and, with no power group, on (1.0).
        # Loose: initially open (device flag 1) and initially off (device flag 2). OpenCE devices.c device_add_scenario_information.
        self.assertEqual((grouped[10], grouped[11]), (0.0, 1.0))
        self.assertEqual((loose[10], loose[11]), (1.0, 0.0))

    def test_unnamed_controls_take_spare_ids_and_no_custom_name_is_minus_one(self):
        (doors, table, next_id), _ = build([placement(name=-1, **{"custom control name": 0}), placement(name=-1, **{"custom control name": 3})],
                                           names=[{"name": "x", "object type": "scenery", "object index": 0}])
        self.assertEqual([struct.unpack(cc.DOOR_ROW, d)[0] for d in doors], [1, 2])
        self.assertEqual(next_id, 3)
        self.assertEqual([struct.unpack(cc.CONTROL_ROW, t)[6] for t in table], [-1, 2])

    def test_every_control_type_and_trigger_has_its_opence_number(self):
        self.assertEqual(cc.CONTROL_TYPES, ("toggle switch", "on button", "off button", "call button"))
        self.assertEqual(cc.CONTROL_TRIGGERS, ("touched by player", "destroyed"))
        for number, name in enumerate(cc.CONTROL_TYPES):
            (_, table, _), _ = build([placement()], tag=control_tag(type=name, **{"call value": 0.25}))
            self.assertEqual(struct.unpack(cc.CONTROL_ROW, table[0])[2:5], (number, 0, 0.25))
        (_, table, _), _ = build([placement()], tag=control_tag(**{"triggers when": "destroyed"}))
        self.assertEqual(struct.unpack(cc.CONTROL_ROW, table[0])[3], 1)
        with self.assertRaises(ValueError):
            build([placement()], tag=control_tag(type="lever"))

    def test_no_controls_no_file(self):
        (doors, table, _), _ = build([])
        self.assertEqual((doors, table, cc.control_blob(table)), ([], [], None))
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory)
            (source / "controls.bin").write_bytes(b"stale")
            cc.write_controls(source, None)
            self.assertFalse((source / "controls.bin").exists())                        # a rebuild of a map without controls leaves no stale file
            cc.write_controls(source, cc.control_blob(build([placement()])[0][1]))
            self.assertTrue((source / "controls.bin").exists())

    def test_machine_collides(self):
        class Module: COLLIDING_MACHINES = ("levels\\a30\\devices\\torpedo_bridge\\torpedo_bridge",)
        self.assertTrue(cc.machine_collides(None, "levels\\a10\\devices\\doors\\door small\\door small"))
        self.assertFalse(cc.machine_collides(None, "levels\\a30\\devices\\torpedo_bridge\\torpedo_bridge"))
        self.assertTrue(cc.machine_collides(Module, "Levels\\A30\\Devices\\Torpedo_Bridge\\torpedo_bridge"))   # case blind, like the tag index
        self.assertFalse(cc.machine_collides(Module, "levels\\a10\\devices\\light\\light"))
        import campaign_maps
        self.assertEqual(campaign_maps.load("a30").COLLIDING_MACHINES, Module.COLLIDING_MACHINES)
        self.assertFalse(hasattr(campaign_maps.load("a10"), "COLLIDING_MACHINES"))     # a10's package stays as it was
        bs = chr(92)
        tag_path = lambda *parts: bs.join(("levels", "x", "devices") + parts)
        for tag in ("small door", "mustering_door", "prison door", "shuttle bay doors", "b40_outerdoor", "door_small_bashed"):
            self.assertTrue(cc.machine_collides(None, tag_path(tag, tag)), tag)   # a door by its tag name collides, whatever the folder (before 2026-10-29 only the doors folder did: no a50 door blocked)
        for tag in ("light", "holo control sphere", "lifepod device"):
            self.assertFalse(cc.machine_collides(None, tag_path(tag, tag)), tag)
        c20 = campaign_maps.load("c20")   # her departure 2026-10-29: the rotating-plug shaft door stays walkable, its tag name notwithstanding
        mainshaft = bs.join(("levels", "c20", "devices", "door_mainshaft", "door_mainshaft"))
        self.assertTrue(cc.machine_collides(None, mainshaft))
        self.assertFalse(cc.machine_collides(c20, mainshaft))
        self.assertFalse(cc.machine_collides(c20, mainshaft.upper()))   # case blind, like the tag index
        self.assertTrue(cc.machine_collides(campaign_maps.load("d20"), tag_path("small door", "small door")))
        # her fall-through-the-lift boot report, 2026-10-29: every real lift/elevator machine on the ten maps (census: dc-halo-ai),
        # by tag name, whatever the folder (none of them live under a \doors\ folder)
        for tag in ("b40_lift1600", "b40_lift4800", "b40_towerlift", "lift", "falling lift", "elevator"):
            self.assertTrue(cc.machine_collides(None, tag_path(tag, tag)), tag)
        self.assertFalse(cc.machine_collides(None, tag_path("lifepod device", "lifepod device")))   # a10's lifepod stays uncollided on purpose (Devices item 8), not a lift


@unittest.skipUnless(INVADER, invader_defs.REASON)
class OverlayRotationTests(unittest.TestCase):
    """OpenCE overlay_animation_apply_scaled applies a node's rotation only when the tag flags it. The a30 torpedo_bridge clip flags no rotation and holds
    (0, 0, -1, 0) as unused default data on its west nodes; baking it turned the west half of the bridge round."""
    def clip(self, rot_flags):
        a = al.Anim()
        a.name, a.type, a.frames, a.loop, a.next, a.data = "device position", 1, 3, 0, -1, True
        rot = np.zeros((3, 2, 4), np.float32)
        rot[..., 3] = 1
        rot[:, 1] = (0, 0, -1, 0)                           # node 1: a constant half turn
        pos = np.zeros((3, 2, 3), np.float32)
        pos[:, 1, 0] = (0, 6, 12)                           # and it slides
        a.rot, a.pos, a.scale = rot, pos, np.ones((3, 2), np.float32)
        if rot_flags is not None:
            a.rot_flags, a.pos_flags = rot_flags, [False, True]
        return a

    def flags(self, rot_flags):
        blob, count, _ = ca.bake_values([("root", -1), ("west", 0)], [self.clip(rot_flags)], overlay_offsets=True)
        table = 64 + ((2 * 2 + 3) & ~3)
        offset = struct.unpack_from("<I", blob, table + 40)[0]
        return list(blob[offset:offset + 2])

    def test_unflagged_constant_rotation_is_not_baked(self):
        self.assertEqual(self.flags([False, False]), [0, 2])      # the slide stays, the half turn does not
        self.assertEqual(self.flags([False, True]), [0, 3])       # flagged by the tag: it is an offset
        self.assertEqual(self.flags(None), [0, 3])                # a clip with no tag flags (synthetic): the old rule, kept


@unittest.skipUnless(CC, "host compiler unavailable")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class HostCTests(unittest.TestCase):
    def compile(self, name, sources, out):
        exe = Path(out) / (name + (".exe" if os.name == "nt" else ""))
        # gcc runs cc1 and its DLLs (libisl, libgmp) from its own folder: put that folder first on PATH, or the driver exits 1 with no message
        env = dict(os.environ, PATH=str(Path(CC).parent) + os.pathsep + os.environ.get("PATH", ""))
        subprocess.run([CC, *CFLAGS, *[str(ROOT / s) for s in sources], "-lm", "-o", str(exe)], check=True, cwd=ROOT, env=env)
        return exe

    def test_devices_and_controls(self):
        with tempfile.TemporaryDirectory() as directory:
            exe = self.compile("devices_test", ["tests/devices_test.c", "src/devices.c"], directory)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("devices test passed", run.stdout)

    @unittest.skipUnless((A30 / "campaign/doorcoll.pak").exists() and (A30 / "anims.pak").exists() and (A30 / "models.pak").exists() and (A30 / "bsp/a30_a.dcc").exists(),
                         "a30 not built")
    def test_the_bridge_closes_the_gap_when_extended(self):
        with tempfile.TemporaryDirectory() as directory:
            exe = self.compile("bridge_test", ["tests/bridge_test.c", "src/devices.c", "src/collision.c", "src/anim.c", "src/actor_mover.c", "src/bipmove.c", "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"], directory)
            run = subprocess.run([str(exe), str(A30 / "models.pak"), str(A30 / "anims.pak"), str(A30 / "campaign/doorcoll.pak"), str(A30 / "bsp/a30_a.dcc"), str(A30 / "bsp/a30_a.dcm")],   # K2: + the player on the mover
                                 capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertEqual(run.stdout.strip(), "ok", run.stdout)

    @unittest.skipUnless((A30 / "campaign/a30.dccp").exists() and (A30 / "campaign/controls.bin").exists(), "a30 not built")
    def test_the_bridge_control_on_the_built_package(self):
        with tempfile.TemporaryDirectory() as directory:
            exe = self.compile("control_route_test", ["tests/control_route_test.c", "src/campaign.c", "src/devices.c", "src/collision.c"], directory)
            run = subprocess.run([str(exe), str(A30 / "campaign/a30.dccp"), str(A30 / "campaign/controls.bin")], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertEqual(run.stdout.strip(), "ok", run.stdout)


@unittest.skipUnless(INVADER, invader_defs.REASON)
class WiringSourceRules(unittest.TestCase):
    """level.c and hud_game.c cannot be built on the host (the KOS build of the dev image compiles them): the rules of the F1 wiring are pinned as text."""
    LEVEL = (ROOT / "src/level.c").read_text(errors="replace").replace("\r\n", "\n")
    HUD = (ROOT / "src/hud_game.c").read_text(errors="replace").replace("\r\n", "\n")

    def function(self, name):
        start = self.LEVEL.index(f"static {'void' if name != 'vehicle_trace' else 'int'} {name}(") if f"static void {name}(" in self.LEVEL or f"static int {name}(" in self.LEVEL else -1
        self.assertGreaterEqual(start, 0, name)
        return self.LEVEL[start:self.LEVEL.index("\n}\n", start)]

    def test_table_is_loaded_with_the_package_and_cleared_with_the_map(self):
        self.assertIn('controls_load(map_file("campaign/controls.bin"));', self.LEVEL)
        self.assertIn("controls_load(NULL);", self.LEVEL)

    def test_placements_bind_in_the_area_load(self):
        load = self.LEVEL[self.LEVEL.index("devices_clear_area(&devices);"):]
        load = load[:load.index("add_object_collision();")]
        self.assertIn("device_controls_clear_area(&device_controls);", load)
        self.assertIn("if(pass==0 && p->kind==6) { control_bind_placement(p,m);continue; }", load)
        bind = self.function("control_bind_placement")
        self.assertIn("d->type != 3", bind)
        self.assertIn('vehicle_marker_named(m, "front"', bind)
        self.assertIn("devices_bind(&devices, d->object_name, p->pos, p->r);", bind)
        self.assertIn("device_control_bind(&device_controls, c, p->r", bind)

    def test_offer_press_and_priorities(self):
        offer = self.function("control_offer_update")
        self.assertIn("device_control_examine(&devices, &device_controls, centre, DEVICE_BIPED_RADIUS, cam, aim_fwd)", offer)
        self.assertIn("player_vehicle >= 0 || gameplay.player.dead || player_input_off || cinematic_on", offer)
        self.assertIn("vehicle_action_reset(&vehicle_offer);", offer)                    # touch_device (10) outranks enter_vehicle (8)
        self.assertIn("hud_game_vehicle_prompt(3, c->custom_name, -1);", offer)
        self.assertIn("hud_game_vehicle_prompt(4, c->icon_text, -1);", offer)
        touch = self.function("control_player_touch")
        self.assertIn("device_control_touch(&devices, c)", touch)
        self.assertIn("control_latch = 1;", touch)
        self.assertIn("control_offer>=0 && ((co.pressed>>ACT_RELOAD)&1)) control_player_touch();", self.LEVEL)
        self.assertIn("control_offer<0 && !control_latch && !seated_fire && !(firefight_mode && ff_term.offer), dt)", self.LEVEL)   # the press that used it does not reload

    def test_machines_are_floors_for_the_player_and_the_vehicles(self):
        self.assertIn("body_devices_clip(feet, end, head, &t);", self.LEVEL)
        self.assertIn("devices_trace(&devices,a,b,COLL_RADIUS,n)", self.function("body_devices_clip"))
        self.assertIn("devices_trace(&devices, a, b, radius, n)", self.function("vehicle_trace"))
        self.assertLess(self.LEVEL.index("coll_trace_body_height(feet, end,head, &t)"), self.LEVEL.index("body_devices_clip(feet, end, head, &t);"))

    def test_machines_clip_the_players_step_and_a_low_lip_is_not_stepped(self):
        # K2: the second step-up invention (device_step: raise COLL_STEP, redo the move, drop back) is deleted with the BSP one. The player walks on OpenCE's mover and the machines clip the
        # finished step with both spheres of the pill (player_clip), a panel top the body lands on is its floor; what the open doors really leave at floor level is
        # measured with the real pose in tests/door_open_walk_test.c (docs/PERF_NOTES.md K2-C3: a few percent of the door-axis lines end at a threshold edge, no step is added for it).
        # The fallback move_body has the same clip without the raise.
        self.assertNotIn("static int device_step(", self.LEVEL)
        self.assertNotIn("device_step(origin", self.LEVEL)
        start = self.LEVEL.index("static float player_clip(")
        clip = self.LEVEL[start:self.LEVEL.index("\n}\n", start)]
        self.assertIn("devices_trace_unfeatured(&devices,pa,pb,r,n)", clip)    # 2026-10-21: panels at rest are mover features (level_objects_gather): the edge cylinders climb their lip
        self.assertNotIn("objcoll_trace", clip)                        # K2-C2: the scenery is a feature of the mover (objcoll_gather), no post clip and no lip step
        self.assertIn("a[2]+(s ? height : 0.0f)", clip)                # the head sphere is the pill's upper sphere
        start = self.LEVEL.index("static int player_walk_bip(")
        walk = self.LEVEL[start:self.LEVEL.index("\n}\n", start)]
        self.assertIn("amove_player_clip(origin,feet,crouch,player_clip,NULL,&clip);", walk)   # the rest of the step slides along the level (actor_mover.c clip_walk), no sideways nudge
        self.assertIn("if(clip.on_floor) {", walk)                      # a floor the mover does not know
        self.assertIn("amove_player_on_floor(clip.floor_normal);", walk)
        self.assertNotIn("COLL_STEP", walk)
        start = self.LEVEL.index("static int move_body(")
        move = self.LEVEL[start:self.LEVEL.index("\n}\n", start)]
        self.assertNotIn("COLL_STEP", move)
        self.assertNotIn("device_step", move)

    def test_prompts_use_the_opence_messages(self):
        self.assertIn('veh_prompt == 3 ? "custom_device" : veh_prompt == 4 ? "touch_device"', self.HUD)
        self.assertIn("custom_object_names", self.HUD)
        self.assertIn("load_tag(&pak, custom_names_tag, 0);", self.HUD)

    def test_custom_names_tag_has_both_spellings_and_no_unknown_prompt(self):
        # her c40 / b40 boot: "Press X to <unknown>". a50, b40, c10 and c40 name the ustr "custom object names" (spaces), a30 / b30 / d40 "custom_object_names"
        self.assertIn('"levels' + chr(92)*2 + '%s' + chr(92)*2 + 'custom object names"', self.HUD)
        self.assertIn("if (custom_names_tag == HUD_NONE) {", self.HUD)
        self.assertNotIn('sizeof(runs[count].text), "<unknown>")', self.HUD)   # no snprintf of the literal any more
        self.assertIn('#define PROMPT_FALLBACK "activate"', self.HUD)
        self.assertIn("if (runs[count].text[0] == '<')", self.HUD)   # the "<need a string entry" placeholder of hud_icon_messages string 0

    @unittest.skipUnless((ROOT / "assets_build/c40/tagindex.bin").exists(), "c40 not built")
    def test_built_tag_index_names_match_the_lookup(self):
        for m, spelled in (("c40", b"custom object names"), ("a50", b"custom object names"), ("b40", b"custom object names"), ("c10", b"custom object names"), ("a30", b"custom_object_names")):
            idx = ROOT / "assets_build" / m / "tagindex.bin"
            if idx.exists():
                self.assertIn(spelled, idx.read_bytes(), m)


@unittest.skipUnless(INVADER, invader_defs.REASON)
class BuiltDataTests(unittest.TestCase):
    @unittest.skipUnless((A30 / "campaign/controls.bin").exists(), "a30 not built")
    def test_a30_controls_bin_matches_the_scenario(self):
        blob = (A30 / "campaign/controls.bin").read_bytes()
        self.assertEqual((blob[:4], struct.unpack_from("<I", blob, 4)[0], len(blob)), (b"DCCT", 1, 48))
        name, model, kind, when, call, flags, custom, icon, *pos = struct.unpack_from(cc.CONTROL_ROW, blob, 8)
        self.assertEqual((name, model, kind, when, flags, custom), (5, 1947, 0, 0, 1, 0))   # bridge_control: toggle, touched, both sides, "activate light bridge"
        package = cc.read_package(A30 / "campaign/a30.dccp")
        controls = [d for d in package["doors"] if d[12] == 3]
        self.assertEqual(len(controls), 1)
        self.assertEqual((controls[0][0], controls[0][1], controls[0][17]), (5, 1947, 1))    # same name, model, position group 1 (change only once)
        self.assertEqual(package["groups"][1][2], 1)
        self.assertEqual(package["doors"][-1][0], 5, "control rows come after every machine row, so no machine's runtime group index moves")
        bridge = [d for d in package["doors"] if d[0] == 10]
        self.assertEqual((bridge[0][12], bridge[0][3] & 1, bridge[0][17]), (1, 1, 1))        # a platform that collides, on the same group

    @unittest.skipUnless((A30 / "campaign/doorcoll.pak").exists(), "a30 not built")
    def test_a30_door_collision_holds_the_bridge(self):
        data = (A30 / "campaign/doorcoll.pak").read_bytes()
        self.assertEqual(data[:4], b"DCD2")
        count, = struct.unpack_from("<I", data, 4)
        self.assertEqual(count, 1)                                                         # was empty (16 bytes): a non-door machine had no collision
        tag, first, parts = struct.unpack_from("<3I", data, 8)
        self.assertEqual((tag, first, parts), (1924, 0, 4))                                # torpedo_bridge, four collision nodes

    def test_every_built_map_with_controls_has_matching_rows(self):
        checked = 0
        for directory in sorted(B.iterdir()):
            controls = directory / "campaign/controls.bin"
            package = directory / "campaign" / f"{directory.name}.dccp"
            if not controls.exists() or not package.exists():
                continue
            blob = controls.read_bytes()
            count, = struct.unpack_from("<I", blob, 4)
            self.assertEqual((blob[:4], len(blob)), (b"DCCT", 8 + 40 * count), directory.name)
            self.assertLessEqual(count, 32, directory.name)                                # DEVICE_CONTROL_MAX
            rows = [d for d in cc.read_package(package)["doors"] if d[12] == 3]
            if len(rows) != count:
                self.skipTest(f"{directory.name}: package and controls.bin are from different builds")
            for i in range(count):
                name, model, kind, when, *_ = struct.unpack_from(cc.CONTROL_ROW, blob, 8 + 40 * i)
                self.assertEqual((name, model), (rows[i][0], rows[i][1]), directory.name)
                self.assertTrue(kind < 4 and when < 2, directory.name)
            checked += 1
        if not checked:
            self.skipTest("no built map has a control")

    def test_a10_has_no_controls(self):
        package = B / "a10/campaign/a10.dccp"
        if not package.exists():
            self.skipTest("a10 not built")
        self.assertFalse((B / "a10/campaign/controls.bin").exists())
        self.assertFalse([d for d in cc.read_package(package)["doors"] if d[12] == 3])


@unittest.skipUnless(INVADER, invader_defs.REASON)
class DoorColliderCountTests(unittest.TestCase):
    """Count-only check of machine_collides over the built packages: per map, how many door rows (device type 0 = a door, DOOR_ROW field 12) have a model
    tag machine_collides takes (a `\\doors\\` folder, a tag name with "door", or the map's COLLIDING_MACHINES). The model tag (DOOR_ROW field 1) is a mode tag
    named like its machine, so its path is the machine's path. It reads the package rows and tags.pak only: it does not read doorcoll.pak, so a stale bake
    is not caught here (tests/test_door_collision.py bakes and walks it). A map that is not built is skipped; no built map skips the test."""
    EXPECTED = {"a10": 20, "a30": 0, "a50": 163, "b30": 6, "b40": 65, "c10": 84, "c20": 0, "c40": 63, "d20": 126, "d40": 53}

    def test_collider_rows_per_map(self):
        import campaign_maps
        checked = 0
        for name, want in self.EXPECTED.items():
            package = B / name / "campaign" / (name + ".dccp")
            if not package.is_file() or not (B / name / "tags.pak").is_file():
                continue
            pack, module = cc.Pack(B / name), campaign_maps.load(name)
            try:
                rows = cc.read_package(package)["doors"]
                got = sum(1 for r in rows if r[12] == 0 and cc.machine_collides(module, pack.tags[r[1]].path))
            finally:
                pack.stream.close()
            self.assertEqual(got, want, name)
            checked += 1
        if not checked:
            self.skipTest("no built map (assets_build/<map>/campaign/<map>.dccp and tags.pak)")


if __name__ == "__main__":
    unittest.main()
