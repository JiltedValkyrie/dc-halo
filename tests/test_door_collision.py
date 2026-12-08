"""The baked OpenCE door collision: a crouched body passes under the half-closed gate, a standing one does not."""
import os
import re
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tests"))
from test_object_collision_convert import coll_tag, dcmd  # noqa: E402
sys.path.insert(0, str(ROOT / "tools/assets"))
import collision_parts as cparts  # noqa: E402
import convert_campaign as cc  # noqa: E402


def machine_model_tags(base):
    """(decks, obstacles): the model tags of this built map's non-door machines that collide (convert_campaign.machine_tag_collides). Decks are the walkable ones -- lifts, elevators and the c10
    energy bridge (a name saying lift / elevator / bridge): door_open_walk_test.c reports them on their own line and asserts a body
    standing on the extended deck is not blocked. Obstacles (c20's platforms, d40's engine pistons, louvres and signal lights, alert lights) are colliders that block by design: left out of the sweep."""
    if not (base / "tags.pak").exists() or not (base / "tagindex.bin").exists():
        return [], []
    import campaign_maps
    module = campaign_maps.load(base.name)
    pack = cc.Pack(base)
    decks, obstacles = [], []
    try:
        scenario = next(pack.node(i) for i, t in pack.tags.items() if t.cls == "scnr")
        for entry in scenario["machine palette"]:
            mach = pack.dep(entry, "name")
            if mach == cc.NONE or not cc.machine_tag_collides(pack, module, mach):
                continue
            full = pack.tags[mach].path.lower()
            last = full.rsplit("\\", 1)[-1]
            if "door" in last or "\\doors\\" in full:
                continue
            model = pack.dep(pack.node(mach), "model")
            if model == cc.NONE:
                continue
            deck = any(w in last for w in ("lift", "elevator", "bridge")) and "piston" not in last   # c20's platforms rest ON the model origin (a slab z -0.8 .. 0.7): the sweep's floor is inside them
            (decks if deck else obstacles).append(model)
        return decks, obstacles
    finally:
        pack.stream.close()


def floor_machine_model_tags(base):
    """The model tags of this built map's non-door machines that collide (convert_campaign.machine_tag_collides: lifts, elevators, the c10 energy bridge, platforms, pistons):
    door_open_walk_test.c's headline sweep assumes a vertical door panel, so these floor-travel slabs (her fall-through-the-lift
    report, 2026-10-29) are reported on their own line like the a30 bridge, not asserted against the door-shaped invariant."""
    if not (base / "tags.pak").exists() or not (base / "tagindex.bin").exists():
        return []
    import campaign_maps
    module = campaign_maps.load(base.name)
    pack = cc.Pack(base)
    try:
        scenario = next(pack.node(i) for i, t in pack.tags.items() if t.cls == "scnr")
        tags = []
        for entry in scenario["machine palette"]:
            mach = pack.dep(entry, "name")
            if mach == cc.NONE or not cc.machine_tag_collides(pack, module, mach):
                continue
            full = pack.tags[mach].path.lower()
            path = full.rsplit("\\", 1)[-1]
            if "door" in path or ("\\doors\\" in full):
                continue   # a door panel keeps the door-shaped invariant; everything else with a collider (lifts, elevators, the c10 energy bridge, c20 platforms, d40 pistons and lights) is a floor machine
            model = pack.dep(pack.node(mach), "model")
            if model != cc.NONE:
                tags.append(model)
        return tags
    finally:
        pack.stream.close()


class DoorCollisionTests(unittest.TestCase):
    def test_one_part_per_node(self):
        """OpenCE collision_models.c collision_model_test_vector: one bsp per node (bsps[0] on the DC), region NONE skipped."""
        raw, nodes = coll_tag([(0, [1, 2]), (-1, [1]), (0, [3, 1, 1])])
        parts = cparts.node_parts(raw, nodes, cparts.node_world(dcmd([(0, 0, 0)] * 3)))
        self.assertEqual([p[0] for p in parts], [0, 2])
        self.assertEqual([struct.unpack_from("<I", p[2], 8)[0] for p in parts], [1, 3])

    def test_pack_parts_door(self):
        self.assertEqual(cparts.PART.size, 56)
        self.assertEqual(cparts.PART_DOOR.size, 88)
        ident = [[1, 0, 0, 0], [0, 1, 0, 0], [0, 0, 1, 0]]
        end = 8 + 2 * 88
        table, pad, body = cparts.pack_parts([(ident, b"x" * 5, 3, 0, -1, -2, -3, 1, 2, 3), (ident, b"y" * 16, 4, 0, 0, 0, 0, 1, 1, 1)],
                                             end, cparts.PART_DOOR)
        self.assertEqual(len(table), 176)
        at = (end + 15) & ~15
        self.assertEqual(len(pad), at - end)
        self.assertEqual(struct.unpack_from("<2IiI6f", table, 48), (at, 5, 3, 0, -1, -2, -3, 1, 2, 3))
        self.assertEqual(struct.unpack_from("<2I", table, 88 + 48), (at + 16, 16))
        t56, _, _ = cparts.pack_parts([(ident, b"z")], 8)
        self.assertEqual(len(t56), 56)

    def test_baked_layout(self):
        pak = ROOT / "assets_build/a10/campaign/doorcoll.pak"
        if not pak.exists():
            self.skipTest("doorcoll.pak not baked")
        data = pak.read_bytes()
        self.assertEqual(data[:4], b"DCD2")
        count, = struct.unpack_from("<I", data, 4)
        rows = [struct.unpack_from("<3I", data, 8 + 12 * i) for i in range(count)]
        total = sum(r[2] for r in rows)
        for i in range(total):
            offset, size = struct.unpack_from("<2I", data, 8 + 12 * count + 88 * i + 48)
            self.assertEqual(offset % 16, 0)
            self.assertEqual(data[offset:offset + 4], b"DCCB")
            self.assertLessEqual(offset + size, len(data))
            node, _pad, *bounds = struct.unpack_from("<iI6f", data, 8 + 12 * count + 88 * i + 56)
            self.assertGreaterEqual(node, 0)
            self.assertTrue(all(bounds[k] <= bounds[k + 3] for k in range(3)))

    def test_runtime(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host compiler unavailable")
        pak = ROOT / "assets_build/a10/campaign/doorcoll.pak"
        if not pak.exists():
            self.skipTest("doorcoll.pak not baked (tools/assets/convert_door_collision.py)")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "door_collision_test.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Dmemalign(a,n)=malloc(n)",
                            "-I" + str(ROOT / "src"), "-I" + str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/door_collision_test.c"), str(ROOT / "src/devices.c"),
                            str(ROOT / "src/collision.c"), "-lm", "-o", str(exe)], check=True)
            run = subprocess.run([str(exe), str(pak)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("passed", run.stdout)


# Shut doors whose own open pose opens no passage along their axis, by map and model tag (the walk test prints "shut no passage model <tag>").
# Empty: c20 door_mainshaft (model 457, its clip turns a 1.4 wu square plug 90 degrees, so no passage ever opens) is NOT baked since her decision 2026-10-29
# (campaign_maps/c20.py NOT_COLLIDING_MACHINES, a Dreamcast departure); a door that blocks in both poses would have to be listed here.
NO_PASSAGE = {}


class OpenDoorTests(unittest.TestCase):
    def test_open_doors_are_posed_by_the_real_overlay_and_open_a_passage(self):
        """K2 / K2-C3: level.c no longer has device_step (the second step-up invention, for the lips of door panels). The player's step is clipped by the panels with both spheres of the
        pill (player_clip). tests/door_open_walk_test.c poses EVERY node of every baked model with the real device overlay (models.pak + anims.pak, the `device position` clip at frame
        position * (frames - 1): closed, open, and three part-open values; no lift, no hiding), walks the body 0.3 wu in 8 headings from a 0.1 wu lattice and walks the door's own axis
        on 0.05 wu lines across the width the panels cover. A panel's floor-level end is a convex hull with slanted faces (the coll tag's own planes), so the lines within
        CORNER_WU of the bounds' ends may pass a closed door; the centre of every closed door must shut (`closed centre passes`). The a30 bridge (a floor machine: 80% of the sweeps of the first, lifted-pose version of this test) is reported on its own."""
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host compiler unavailable")
        maps = [m for m in sorted(p.parent.parent.name for p in (ROOT / "assets_build").glob("*/campaign/doorcoll.pak"))
                if (ROOT / "assets_build" / m / "models.pak").exists() and (ROOT / "assets_build" / m / "anims.pak").exists()]
        if not maps:
            self.skipTest("doorcoll.pak / models.pak / anims.pak not baked (tools/assets/convert_door_collision.py)")
        # The aggregate door count and bridge assertions need both campaign maps;
        # a multiplayer-only bake has no doors and cannot exercise this coverage.
        missing = sorted({"a10", "a30"} - set(maps))
        if missing:
            self.skipTest("campaign door/bridge coverage not baked: " + ", ".join(missing))
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "door_open_walk_test.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Dmemalign(a,n)=malloc(n)",
                            "-I" + str(ROOT / "src"), "-I" + str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/door_open_walk_test.c"), str(ROOT / "src/devices.c"), str(ROOT / "src/collision.c"), str(ROOT / "src/anim.c"),
                            str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"), "-lm", "-o", str(exe)], check=True)
            posed = shut = passage = 0
            closed_blocked = open_lines = open_pass = open_lip = bridge_lines = 0
            for m in maps:
                base = ROOT / "assets_build" / m
                decks, obstacles = machine_model_tags(base)
                tags = ",".join(str(t) for t in decks)
                run = subprocess.run([str(exe), str(base / "campaign/doorcoll.pak"), str(base / "models.pak"), str(base / "anims.pak"), "", tags, ",".join(str(t) for t in obstacles)],
                                      capture_output=True, text=True)
                self.assertEqual(run.returncode, 0, f"{m}: {run.stdout}{run.stderr}")
                pose = {name: tuple(int(v) for v in vals) for name, *vals in
                        re.findall(r"^pose (\S+) tried (\d+) blocked (\d+) lip (\d+) door-axis lines (\d+) pass (\d+)$", run.stdout, re.M)}
                self.assertEqual(set(pose), {"closed", "open", "quarter", "half", "three-quarters"}, run.stdout)
                models, unposed, opened, shut_here = (int(v) for v in re.search(
                    r"^doors: (\d+) models posed, (\d+) unposed \(no device position clip\), (\d+) of (\d+) closed-shut models open a passage along their axis$", run.stdout, re.M).groups())
                posed += models
                shut += shut_here
                passage += opened
                no_passage = {int(v) for v in re.findall(r"^shut no passage model (\d+)$", run.stdout, re.M)}
                self.assertEqual(no_passage, NO_PASSAGE.get(m, set()), f"{m}: shut doors whose open pose opens no passage (the pinned list, see NO_PASSAGE)")
                self.assertEqual(opened + len(no_passage), shut_here, f"{m}: a door that is shut when closed must open a passage along its axis when posed open")
                closed = pose["closed"]
                centre = int(re.search(r"^closed centre passes (\d+)", run.stdout, re.M).group(1))
                self.assertEqual(centre, 0, f"{m}: the closed doors must shut the axis lines across the panel, more than CORNER_WU inside its ends (the control; an empty model would pass trivially)")
                if models:
                    self.assertGreater(closed[1], 100, m)          # the closed doors do block sweeps
                    self.assertGreater(pose["open"][4], 0, m)
                closed_blocked += closed[1]
                open_lines += pose["open"][3]
                open_pass += pose["open"][4]
                open_lip += pose["open"][2]
                bridge = re.search(r"^bridge \(floor machine, not in the headline\): closed blocked (\d+) of (\d+), open blocked (\d+) of (\d+), lip (\d+)$", run.stdout, re.M)
                if bridge:
                    bridge_lines += int(bridge.group(4))
                    self.assertEqual(int(bridge.group(3)), 0, f"{m}: the extended bridge deck must not block a body standing on it")
            self.assertGreater(posed, 10)                       # a10 alone has 9 posed door models
            self.assertGreater(closed_blocked, 1000)
            # the numbers of the real pose (docs/PERF_NOTES.md K2-C3): a door axis line either passes or is a wall; a lip (stopped, but passes with the body raised 0.12 wu = the deleted
            # device_step's rescue) is a few percent of the lines of the open pose, never the rule
            self.assertGreater(open_pass * 3, open_lines)       # at least a third of the lines get through an open doorway
            self.assertLess(open_lip * 10, open_pass)           # lips are under a tenth of the passable lines
            self.assertGreater(bridge_lines, 0)                 # a30 reported on its own
