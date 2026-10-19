"""Vehicles spec P-B5: script ops and gameplay flow of the Warthog (docs/VEHICLES.md "Scripts").

* The compiler: the ops of a30 that name a Warthog compile to CAMP_VEHICLE events and CAMP_P_VEH_* predicates (a synthetic script for every op, the real a30 for
  the counts); a vehicle the runtime does not simulate keeps being skipped and logged; the seat label hash is collision free over every label of vehicles.bin.
* The level glue (src/level.c vehicle_script_event, vehicle_campaign_query, vehicle_riders_frame, vehicle_moving_near_player, ...) is regex-copied into a host
  harness with the real src/vehicle.c, src/campaign.c, src/controls.c and src/anim.c over the fixture DCVH blob and a one plane world, with real campaign and
  gameplay structures: enter / exit by script, riders, actor riders, the seat test the compiled predicate asks, the rider freeing, the save rule.
Nothing here touches a user directory: the harness lives in a temporary directory; assets_build is only read.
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
import convert_campaign as cc  # noqa: E402
import export_vehicles as ev  # noqa: E402
import test_vehicle_draw as tvd  # noqa: E402

CC = shutil.which(os.environ.get("CC", "gcc"))
LEVEL = (ROOT / "src/level.c").read_text()
A30 = ROOT / "assets_build" / "a30"
FIXTURE = ROOT / "tests/fixtures/vehicles_warthog_model.json"


# ---------------------------------------------------------------------------------------------------------------------------------------------
# the compiler

def hs_nodes(*statements):
    """Script nodes for nested calls: ['name', arg, ...]; numbers are reals, bools booleans, ('ref', type, n) a typed datum, ('text', s) a string.
    Returns (nodes, [datum of each statement])."""
    nodes, counter = [], [1000]

    def new():
        counter[0] += 1
        return counter[0]

    def build(x):
        d = new()
        if isinstance(x, bool): nodes.append({"datum": d, "flags": 9, "next": cc.NONE, "type_id": 5, "data": int(x), "index_union": 5})
        elif isinstance(x, (int, float)):
            nodes.append({"datum": d, "flags": 9, "next": cc.NONE, "type_id": 6, "data": struct.unpack("<I", struct.pack("<f", x))[0], "index_union": 6})
        elif isinstance(x, tuple) and x[0] == "text": nodes.append({"datum": d, "flags": 9, "next": cc.NONE, "type_id": 9, "data": 0, "index_union": 9, "text": x[1]})
        elif isinstance(x, tuple): nodes.append({"datum": d, "flags": 9, "next": cc.NONE, "type_id": x[1], "data": x[2], "index_union": 0})
        else:
            child = new()
            args = [build(a) for a in x[1:]]
            nodes.append({"datum": d, "flags": 0, "child": child, "index_union": 0, "next": cc.NONE})
            nodes.append({"datum": child, "flags": 1, "text": x[0], "next": args[0] if args else cc.NONE})
            by = {n["datum"]: n for n in nodes}
            for a, b in zip(args, args[1:]): by[a]["next"] = b
        return d

    return nodes, [build(x) for x in statements]


JEEP, PELICAN, GUNNER = ("ref", 36, 0), ("ref", 36, 1), ("ref", 36, 2)
FLAG, VOLUME = ("ref", 12, 5), ("ref", 11, 3)
INVENTORY = {
    "globals": [], "trigger volumes": [{"name": f"v{i}"} for i in range(5)], "scripts": [],
    "object names": [{"name": "jeep", "object type": "vehicle"}, {"name": "pelican", "object type": "vehicle"}, {"name": "gunner", "object type": "biped"}],
    "vehicles": [{"name": 0, "type": 0}, {"name": 1, "type": 1}],
    "vehicle palette": [{"name": {"path": "vehicles\\warthog\\warthog"}}, {"name": {"path": "vehicles\\pelican\\pelican"}}],
}
MODULE = types.SimpleNamespace(threads=lambda inventory, scripts: (), SKIPPED_STATICS={}, MOVIES=(), SIMULATED_VEHICLES=("warthog",))
NO_VEHICLES = types.SimpleNamespace(threads=lambda inventory, scripts: (), SKIPPED_STATICS={}, MOVIES=())


class CompilerTests(unittest.TestCase):
    def compiler(self, *statements, strict=False, module=MODULE, expression=False):
        nodes, data = hs_nodes(*statements)
        c = cc.Compiler(INVENTORY, {"nodes": nodes, "expressions": []}, strict=strict, module=module)
        c.owner = "t"
        for d in data: (c.expression if expression else c.statement)(d)
        return c

    def events(self, c):
        return [tuple(r[2:]) for r in c.code if r[0] == cc.OPS["event"] and r[1] == cc.EVENT["vehicle"]]

    def tokens(self, c):
        names = {i: n for n, i in cc.PRED.items()}
        return [(names[op], arg, value) for op, arg, value in c.pred]

    def test_the_event_and_predicate_numbers_are_the_headers(self):
        header = (ROOT / "src/campaign.h").read_text()
        events = "CAMP_MOVIE," + re.search(r"enum \{ CAMP_MOVIE,(.*?)\};", header, re.S).group(1)
        names = [n.strip().split(" ")[0].split("=")[0] for n in re.sub(r"/\*.*?\*/", "", events, flags=re.S).split(",") if n.strip()]
        self.assertEqual(names.index("CAMP_VEHICLE"), cc.EVENT["vehicle"])
        preds = "CAMP_P_CONST," + re.search(r"enum \{ CAMP_P_CONST,(.*?)\};", header, re.S).group(1)
        pnames = [n.strip().split(" ")[0].split("=")[0] for n in re.sub(r"/\*.*?\*/", "", preds, flags=re.S).split(",") if n.strip()]
        self.assertEqual(pnames.index("CAMP_P_VEH_SEAT_TEST"), cc.PRED["veh_seat_test"])
        self.assertEqual(pnames.index("CAMP_P_VEH_IN_VOLUME"), cc.PRED["veh_in_volume"])
        for name, value in (("TELEPORT", 2), ("ENTER", 3), ("EXIT", 4), ("ENTERABLE", 5), ("FREE_RIDERS", 10)):
            self.assertIn(f"CAMP_VEH_{name} = {value}" if name != "FREE_RIDERS" else f"CAMP_VEH_{name} = {value}", header)
        self.assertEqual(cc.VEH_OPS, {"teleport": 2, "enter": 3, "exit": 4, "enterable": 5, "free_riders": 10})
        self.assertIn(f"#define CAMP_VEH_ANY {cc.VEH_ANY}u", header)

    def test_label_hash_matches_the_c_header(self):
        """campaign.h campaign_label_hash and convert_campaign.label_hash are one function: compiled and run for a few strings"""
        if not CC: self.skipTest("host compiler unavailable")
        words = ["w-driver", "W-Driver", "driver", "w-gunner", "W-passenger", "P-riderLF", "cargo", "c_dropship driver", ""]
        with tempfile.TemporaryDirectory() as folder:
            src = Path(folder) / "h.c"
            src.write_text('#include <stdio.h>\n#include "campaign.h"\nint main(void){const char *w[]={' + ",".join('"%s"' % w for w in words) +
                           '};for(unsigned i=0;i<%d;i++)printf("%%u\\n",campaign_label_hash(w[i]));return 0;}\n' % len(words))
            exe = Path(folder) / "h.exe"
            subprocess.run([CC, "-std=c99", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(src), "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout.split()
        self.assertEqual([int(x) for x in out], [cc.label_hash(w) for w in words])
        self.assertEqual(cc.label_hash("W-Driver"), cc.label_hash("w-driver"))

    def test_enter_compiles_for_the_player_and_for_an_actor(self):
        c = self.compiler(["unit_enter_vehicle", ["player0"], JEEP, ("text", "W-Driver")])
        self.assertEqual(self.events(c), [(cc.NONE, 3 | 0 << 8, float(cc.label_hash("w-driver")))])
        ai = ("ref", 17, 0x80010003)
        c = self.compiler(["unit_enter_vehicle", ["unit", ["list_get", ["ai_actors", ai], 1.0]], JEEP, ("text", "w-gunner")])
        self.assertEqual(self.events(c), [(0x80010003, 3, float(cc.label_hash("w-gunner") | 2 << 16))])      # the second living unit: n + 1 = 2

    def test_enter_that_the_port_cannot_do_is_skipped_and_logged(self):
        c = self.compiler(["unit_enter_vehicle", GUNNER, JEEP, ("text", "w-gunner")])            # a named biped has no unit in the port
        self.assertEqual((self.events(c), len(c.skips), c.skips[0]["op"]), ([], 1, "unit_enter_vehicle"))
        c = self.compiler(["unit_enter_vehicle", JEEP, PELICAN, ("text", "cargo")])               # a Warthog into the Pelican: the carrier is phase C
        self.assertEqual((self.events(c), len(c.skips)), ([], 1))
        c = self.compiler(["unit_enter_vehicle", ["player0"], PELICAN, ("text", "p-riderlf")])    # the player into the Pelican: not simulated
        self.assertEqual((self.events(c), len(c.skips)), ([], 1))
        c = self.compiler(["unit_enter_vehicle", ["player0"], JEEP, ("text", "")])                # no seat name: OpenCE does nothing, the compiler says so
        self.assertEqual((self.events(c), len(c.skips)), ([], 1))
        with self.assertRaises(ValueError): self.compiler(["unit_enter_vehicle", GUNNER, JEEP, ("text", "w-gunner")], strict=True)

    def test_exit_enterable_teleport_and_rider_freeing(self):
        c = self.compiler(["unit_exit_vehicle", ["player0"]], ["unit_exit_vehicle", JEEP], ["unit_set_enterable_by_player", JEEP, False],
                          ["unit_set_enterable_by_player", JEEP, True], ["object_teleport", JEEP, FLAG], ["ai_free_units", ["vehicle_riders", JEEP]])
        self.assertEqual(self.events(c), [(cc.NONE, 4 | cc.VEH_ANY << 8, 0.0), (cc.NONE - 1, 4 | 0 << 8, 0.0), (0, 5, 0.0), (1, 5, 0.0), (5, 2, 0.0), (0, 10, 0.0)])
        self.assertEqual(c.skips, [])
        # the Pelican: every one of these stays skipped (phase C)
        c = self.compiler(["unit_set_enterable_by_player", PELICAN, False], ["object_teleport", PELICAN, FLAG], ["ai_free_units", ["vehicle_riders", PELICAN]],
                          ["unit_exit_vehicle", PELICAN])
        self.assertEqual([k["op"] for k in c.skips], ["unit_set_enterable_by_player", "object_teleport", "ai_free_units", "unit_exit_vehicle"])
        self.assertEqual(self.events(c), [])

    def test_a10_keeps_its_cryotube_notes(self):
        """a10 declares no simulated vehicle: unit_enter_vehicle / unit_exit_vehicle stay the staging notes of the cryotube (strict mode, no skip)"""
        c = self.compiler(["unit_enter_vehicle", ["player0"], JEEP, ("text", "stand")], ["unit_exit_vehicle", ["player0"]], strict=True, module=NO_VEHICLES)
        self.assertEqual((self.events(c), len(c.audit), c.code), ([], 2, []))

    def test_player_teleport_is_untouched(self):
        c = self.compiler(["object_teleport", ["player0"], FLAG])
        self.assertEqual([tuple(r[1:4]) for r in c.code if r[0] == cc.OPS["event"]], [(cc.EVENT["teleport"], 5, 0)])

    def test_seat_and_volume_predicates(self):
        c = self.compiler(["vehicle_test_seat_list", JEEP, ("text", "W-driver"), ["players"]], expression=True)
        self.assertEqual(self.tokens(c), [("veh_seat_test", 0, float(cc.label_hash("w-driver")))])
        c = self.compiler(["volume_test_objects", VOLUME, JEEP], ["volume_test_objects_all", VOLUME, JEEP], expression=True)
        self.assertEqual(self.tokens(c), [("veh_in_volume", 0, 6.0), ("veh_in_volume", 0, 7.0)])         # volume 3 * 2 + all
        c = self.compiler(["not", ["volume_test_objects", VOLUME, JEEP]], expression=True)
        self.assertEqual(self.tokens(c), [("veh_in_volume", 0, 6.0), ("not", 0, 0.0)])                  # under `not` it is the same real predicate, not the arrival constant
        c = self.compiler(["vehicle_test_seat_list", PELICAN, ("text", "p-riderlf"), ["players"]], expression=True)
        self.assertEqual((len(c.skips), c.skips[0]["kind"]), (1, "predicate"))                           # the Pelican: skipped, the proceed constant
        c = self.compiler(["vehicle_test_seat_list", JEEP, ("text", "w-driver"), ["ai_actors", ("ref", 17, 1)]], expression=True)
        self.assertEqual(len(c.skips), 1)                                                                # only the players list exists

    def test_the_skip_constant_of_a_seat_test_still_proceeds_at_a_gate(self):
        """vehicle_test_seat_list of a Pelican in a sleep_until proceeds (D1), the Warthog's does not: it is a real predicate and waits for the seat"""
        nodes, data = hs_nodes(["sleep_until", ["vehicle_test_seat_list", PELICAN, ("text", "p-riderlf"), ["players"]]],
                               ["sleep_until", ["vehicle_test_seat_list", JEEP, ("text", "w-driver"), ["players"]]])
        c = cc.Compiler(INVENTORY, {"nodes": nodes, "expressions": []}, strict=False, module=MODULE)
        c.owner = "t"
        for d in data: c.statement(d)
        self.assertEqual([(g["predicates"], g["passes"]) for g in c.gated], [(["vehicle_test_seat_list"], True)])   # one gated wait, the Pelican's; the jeep's is real


@unittest.skipUnless((A30 / "campaign/scripts.json").exists() and (A30 / "tags.pak").exists(), "a30 not extracted")
class RealA30Tests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        import campaign_maps
        cls.report = {}
        cc.package(A30, None, campaign_maps.load("a30"), dry_run=True, report=cls.report)
        cls.comp = cls.report["compiler"]
        cls.inv = json.loads((A30 / "campaign/inventory.json").read_text())

    def test_the_real_ops_and_predicates(self):
        events = [r for r in self.comp.code if r[0] == cc.OPS["event"] and r[1] == cc.EVENT["vehicle"]]
        by_op = {}
        for r in events: by_op[r[3] & 255] = by_op.get(r[3] & 255, 0) + 1
        self.assertEqual({4: 10, 10: 8}, by_op)                      # 10 exits of a cargo Warthog (nothing carries it yet), 8 rider freeings; no enter / teleport / enterable names a Warthog
        jeeps = {i for i, o in enumerate(self.inv["object names"]) if o["name"] in ("jeep", "jeep2", "jeep3")}
        self.assertEqual(jeeps, {r[3] >> 8 for r in events})
        names = {i: n for n, i in cc.PRED.items()}
        seat = [(a, v) for op, a, v in self.comp.pred if names[op] == "veh_seat_test"]
        vol = [(a, v) for op, a, v in self.comp.pred if names[op] == "veh_in_volume"]
        self.assertEqual(29, len(seat))
        self.assertEqual({cc.label_hash("w-driver"), cc.label_hash("w-gunner"), cc.label_hash("w-passenger")}, {int(v) for a, v in seat})
        self.assertEqual(27, len(vol))
        self.assertEqual({jeeps_name for jeeps_name in jeeps}, {a for a, v in seat} | {a for a, v in vol})
        self.assertTrue(all(v % 2 == 0 for a, v in vol))              # volume_test_objects, never _all

    def test_the_rejected_vehicle_ops_are_the_pelican_ones_only(self):
        rejected = {k["op"] for k in self.comp.skips if k["op"] in ("vehicle_test_seat_list", "unit_set_enterable_by_player", "unit_enter_vehicle")}
        self.assertEqual({"vehicle_test_seat_list", "unit_set_enterable_by_player", "unit_enter_vehicle"}, rejected)
        for k in self.comp.skips:
            if k["op"] == "vehicle_test_seat_list": self.assertIn("does not simulate", k["reason"])   # 12: the Pelican riders
        self.assertEqual(12, sum(k["op"] == "vehicle_test_seat_list" for k in self.comp.skips))

    def test_objective_cave_waits_for_the_driver_seat(self):
        """vehicle_test_seat_list is no longer skipped: the cave wait is a real predicate over the jeep (D12), not the proceed constant"""
        track = next(t for t in self.comp.tracks if t[3] == "objective_cave")
        start, count = track[0], track[1]
        names = {i: n for n, i in cc.PRED.items()}
        waits = [r for r in self.comp.code[start:start + count] if r[0] == cc.OPS["wait"]]
        seat_waits = [w for w in waits if any(names[p[0]] == "veh_seat_test" for p in self.comp.pred[w[1]:w[1] + w[2]])]
        self.assertGreaterEqual(len(seat_waits), 2)
        self.assertEqual(-1.0, seat_waits[-1][4])                      # the second one has no timeout: it ends when the player sits in the jeep and not before
        self.assertEqual([], [g["script"] for g in self.comp.gated if g["script"] == "objective_cave"])

    def test_no_label_hash_collides_in_vehicles_bin(self):
        path = A30 / "vehicles.bin"
        if not path.exists(): self.skipTest("a30 vehicles.bin not built")
        blob = path.read_bytes()
        header = struct.unpack_from("<4sHHHH10I", blob, 0)
        off_types, off_seats = header[5], header[10]
        seen = {}
        for t in range(header[3]):
            first, count = struct.unpack_from("<HH", blob, off_types + t * 184 + 140)
            for s in range(count):
                label = blob[off_seats + (first + s) * 152:][:32].split(b"\0")[0].decode("ascii")
                h = cc.label_hash(label)
                if h in seen: self.assertEqual(label.lower(), seen[h].lower(), f"{label} collides with {seen[h]}")   # the lifepods share "driver lifepod": one text, one hash
                seen[h] = label
        self.assertEqual(32, len(seen))   # 33 seats, the two lifepods share "driver lifepod"


# ---------------------------------------------------------------------------------------------------------------------------------------------
# the level glue

def level_function(name):
    return tvd.function(name)


PREFIX = tvd.HARNESS.split("static int live_count(void)")[0]
for old, new in (
    ("typedef struct { uint8_t touched[64], alive[64]; } campaign_t;\ntypedef struct { float pos[3], yaw; unsigned bsp; } campaign_point_t;\nstatic campaign_t campaign;\n"
     "static struct { uint32_t tick; struct { int dead, crouched; } player; } gameplay;\n",
     '#include "campaign.h"\n#include "gameplay.h"\n#include "ai.h"\nstatic campaign_t campaign;\nstatic gameplay_t gameplay;\nstatic ai_state_t ai_state;\nstatic ai_data_t ai_data;\n'),
    ("static campaign_point_t g_start = { { 0.0f, 0.0f, 91.0f }, 0.0f, 0 };\n", ""),
    ("enum { WPN_TRIGGER_IDLE, WPN_TRIGGER_CHARGING, WPN_TRIGGER_CHARGED };\n", "#define VEHICLE_ACTOR_SEAT_DROP 0.35f   /* level.c: the same value, asserted by WiringSourceRules */\n"),
    ("static int campaign_object_alive(const campaign_t *c, uint32_t name, int initially) {\n    if (name >= 64 || !c->touched[name]) return initially;\n    return c->alive[name] != 0;\n}\n", ""),
    ("static const campaign_point_t *campaign_start_point(const campaign_t *c, unsigned bsp) { (void)c; (void)bsp; return &g_start; }\n", ""),
):
    assert old in PREFIX, old[:60]
    PREFIX = PREFIX.replace(old, new)

SCRIPT_FUNCTIONS = ("vehicle_slot_of_name", "vehicle_campaign_query", "vehicle_moving_near_player", "vehicle_script_actor", "vehicle_seat_exit_spot",
                    "vehicle_actor_leave", "vehicle_riders_frame", "vehicle_script_event")

HARNESS = PREFIX.replace("static void vehicle_riders_frame(void) {}   /* P-B5: tests/test_vehicle_scripts.py runs the real one against real actors */\n", "static void vehicle_riders_frame(void);\n") \
    + "\n".join(level_function(n) for n in SCRIPT_FUNCTIONS) + r'''

static int live_count(void) { int n = 0; for (int i = 0; i < VEHICLE_MAX; i++) n += vehicles.v[i].created; return n; }
static campaign_point_t points[2];
static void bit(uint32_t *bits, unsigned i, int on) { if (on) bits[i >> 5] |= 1u << (i & 31); else bits[i >> 5] &= ~(1u << (i & 31)); }
static void create_object(unsigned name, int alive) { bit(campaign.state.object_touched, name, 1); bit(campaign.state.object_alive, name, alive); }
static void reset(void) {
    vehicles_init(&vehicles);
    memset(&campaign.state, 0, sizeof(campaign.state));
    memset(&gameplay, 0, sizeof(gameplay));
    memset(&ai_state, 0, sizeof(ai_state));
    memset(vehicle_ctl, 0, sizeof(vehicle_ctl));
    vehicle_accum = 0; vehicle_preview = vehicle_preview_placed = 0; vehicle_retry_tick = 0;
    vehicle_player_clear();
    campaign.point_count = 2; campaign.points = points;
    campaign.vehicle_query = vehicle_campaign_query;
}
static campaign_event_t ev(uint32_t type, uint32_t arg, uint32_t aux, float value) { campaign_event_t e = { 1, type, arg, aux, value }; return e; }
static void vehicle_op(unsigned op, unsigned name, uint32_t arg, float value) { campaign_event_t e = ev(CAMP_VEHICLE, arg, op | name << 8, value); vehicle_script_event(&e); }
static unsigned hash(const char *s) { return campaign_label_hash(s); }
static int seat_test(unsigned name, const char *label) { return vehicle_campaign_query(NULL, CAMP_VQ_SEAT_TEST, name, hash(label), NULL); }

int main(int argc, char **argv) {
    (void)argc;
    FILE *f = fopen(argv[1], "rb");
    assert(f);
    fseek(f, 0, SEEK_END);
    size_t size = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    void *blob = malloc(size + 32);
    assert(fread(blob, 1, size, f) == size);
    fclose(f);
    assert(vehicles_load(&vehicle_defs, blob, size) == VEHICLE_LOAD_OK);
    for (int i = 0; i < VEHICLE_TYPES_MAX; i++) vehicle_model[i] = -1;
    vehicle_model[0] = 0;
    vehicle_bsp = 0;
    strcpy(points[0].name, "__start_0"); points[0].pos[2] = 91.0f;
    strcpy(points[1].name, "flag"); points[1].pos[0] = 30.0f; points[1].pos[1] = -8.0f; points[1].pos[2] = 95.0f; points[1].yaw = 1.5707963f;
    int jeep = -1;
    for (unsigned i = 0; i < vehicle_defs.placement_count; i++) if (vehicle_defs.placements[i].name_index == 12) jeep = (int)i;
    assert(jeep >= 0);
    memset(vehicle_seat_marker, 0, sizeof(vehicle_seat_marker));
    {
        const float mp[3][3] = { { 0.0f, 0.35f, 0.45f }, { 0.0f, -0.35f, 0.45f }, { -1.1f, 0.0f, 0.7f } };
        for (int s = 0; s < 3; s++) { vehicle_seat_marker[0][s].ok = 1; memcpy(vehicle_seat_marker[0][s].pos, mp[s], 12); vehicle_seat_marker[0][s].r[0] = vehicle_seat_marker[0][s].r[4] = vehicle_seat_marker[0][s].r[8] = 1.0f; }
    }

    /* 1. nothing exists yet: every op is swallowed (OpenCE: the object index is NONE), every predicate false, and nothing is created by an op */
    reset();
    vehicle_op(CAMP_VEH_ENTERABLE, 12, 0, 0); vehicle_op(CAMP_VEH_TELEPORT, 12, 1, 0); vehicle_op(CAMP_VEH_ENTER, 12, CAMP_VEH_UNIT_PLAYER, hash("w-driver"));
    vehicle_op(CAMP_VEH_EXIT, 12, CAMP_VEH_UNIT_SELF, 0); vehicle_op(CAMP_VEH_FREE_RIDERS, 12, 0, 0); vehicle_op(CAMP_VEH_EXIT, CAMP_VEH_ANY, CAMP_VEH_UNIT_PLAYER, 0);
    assert(live_count() == 0 && player_vehicle == -1 && !seat_test(12, "w-driver"));
    float p[3];
    assert(!vehicle_campaign_query(NULL, CAMP_VQ_POSITION, 12, 0, p));

    /* 2. object_create then an op in the same event budget: the op reconciles first, so the vehicle exists for it */
    create_object(12, 1);
    vehicle_op(CAMP_VEH_ENTERABLE, 12, 0, 0);
    assert(live_count() == 1);
    int slot = vehicle_find_placement(&vehicles, jeep);
    assert(slot >= 0 && !vehicles.v[slot].enterable);
    vehicle_op(CAMP_VEH_ENTERABLE, 12, 1, 0);
    assert(vehicles.v[slot].enterable);
    create_object(12, 1);
    vehicle_op(CAMP_VEH_ENTERABLE, 12, 1, 0);
    assert(live_count() == 1);   /* double object_create: still one */

    /* 3. the position the volume predicate asks: the bounding sphere centre, near the vehicle */
    assert(vehicle_campaign_query(NULL, CAMP_VQ_POSITION, 12, 0, p));
    assert(fabsf(p[0] - vehicles.v[slot].com[0]) < 3.0f && fabsf(p[1] - vehicles.v[slot].com[1]) < 3.0f);
    assert(!vehicle_campaign_query(NULL, CAMP_VQ_POSITION, 13, 0, p));   /* another name: no vehicle */

    /* 4. hs_object_teleport to the flag */
    vehicle_op(CAMP_VEH_TELEPORT, 12, 1, 0);
    assert(fabsf(vehicles.v[slot].com[0] - 30.0f) < 1e-4f && fabsf(vehicles.v[slot].com[1] + 8.0f) < 1e-4f && fabsf(vehicles.v[slot].com[2] - 95.0f) < 1e-4f);
    assert(fabsf(vehicles.v[slot].forward[1] - 1.0f) < 1e-4f);
    vehicle_op(CAMP_VEH_TELEPORT, 12, 7, 0);   /* a flag that does not exist: nothing */
    assert(fabsf(vehicles.v[slot].com[0] - 30.0f) < 1e-4f);
    {   /* let it fall and settle on the plane at the flag */
        float focus[3] = { 30.0f, -8.0f, g_floor_z };
        for (int i = 0; i < 200; i++) { gameplay.tick++; vehicles_frame(1.0f / 30.0f, focus); }
        assert(vehicles.v[slot].at_rest && fabsf(vehicles.v[slot].com[2] - (g_floor_z + 0.354f)) < 0.1f);
    }

    /* 5. unit_enter_vehicle for the player: the label chooses the seat, the compiled predicate sees him in it, "driver" is not "w-driver" */
    vehicle_op(CAMP_VEH_ENTER, 12, CAMP_VEH_UNIT_PLAYER, hash("w-driver"));
    assert(player_vehicle == slot && player_seat == 0 && vehicles.v[slot].rider[0] == 1 && vehicles.v[slot].driver == 0);
    assert(seat_test(12, "w-driver") && seat_test(12, "W-DRIVER") && !seat_test(12, "driver") && !seat_test(12, "w-gunner") && !seat_test(13, "w-driver"));
    assert(!vehicle_moving_near_player());   /* seated: the rule is for a player with no parent object */
    /* entering the gunner seat from the driver seat: out of the first (unit_exit_seat_end) and into the other */
    vehicle_op(CAMP_VEH_ENTER, 12, CAMP_VEH_UNIT_PLAYER, hash("w-gunner"));
    assert(player_vehicle == slot && player_seat == 2 && vehicles.v[slot].rider[0] == 0 && vehicles.v[slot].rider[2] == 1 && vehicles.v[slot].driver == -1 && vehicles.v[slot].gunner == 0);
    assert(seat_test(12, "w-gunner") && !seat_test(12, "w-driver"));
    /* a dead player does not board */
    vehicle_op(CAMP_VEH_EXIT, CAMP_VEH_ANY, CAMP_VEH_UNIT_PLAYER, 0);
    assert(vehicles.v[slot].seat_phase == VEHICLE_PHASE_EXIT_DONE);        /* the harness has no clips: the exit is instant */
    { float feet[3] = { 30, -8, g_floor_z }; vehicles_frame(1.0f / 30.0f, feet); }
    assert(player_vehicle == -1 && vehicles.v[slot].rider[2] == 0 && vehicles.v[slot].gunner == -1 && !seat_test(12, "w-gunner"));
    gameplay.player.dead = 1;
    vehicle_op(CAMP_VEH_ENTER, 12, CAMP_VEH_UNIT_PLAYER, hash("w-driver"));
    assert(player_vehicle == -1);
    gameplay.player.dead = 0;
    /* a filled seat is not taken: an actor drives, the player's enter finds no w-driver seat free */
    gameplay.actors[3].occupied = 1; gameplay.actors[3].id = 0; gameplay.actors[3].state = GP_IDLE; gameplay.actors[3].pos[0] = 99.0f;
    campaign.spawn_count = 2;
    static campaign_spawn_t spawns[2];
    memset(spawns, 0, sizeof(spawns));
    spawns[0].id = 0; spawns[0].encounter = 1; spawns[0].squad = 0; spawns[0].platoon = 0;
    spawns[1].id = 1; spawns[1].encounter = 1; spawns[1].squad = 1; spawns[1].platoon = 0;
    campaign.spawns = spawns;
    gameplay.actors[4].occupied = 1; gameplay.actors[4].id = 1; gameplay.actors[4].state = GP_IDLE;
    const uint32_t ref = 1u;   /* the whole encounter 1 (scope 0) */

    /* 6. actor riders (GP_AI_SEATED): the nth living unit of the reference boards, is held at the seat marker, follows the vehicle, is let go on death */
    vehicle_op(CAMP_VEH_ENTER, 12, ref, (float)(hash("w-driver") | 1u << 16));
    assert(vehicles.v[slot].rider[0] == 2 && vehicles.v[slot].driver == 4 && (gameplay.actors[3].ai_flags & GP_AI_SEATED) && !(gameplay.actors[4].ai_flags & GP_AI_SEATED));
    assert(!seat_test(12, "w-driver"));                                     /* an occupant that is not in the players list */
    vehicle_op(CAMP_VEH_ENTER, 12, CAMP_VEH_UNIT_PLAYER, hash("w-driver"));  /* the seat is filled: the player stays on foot */
    assert(player_vehicle == -1);
    vehicle_op(CAMP_VEH_ENTER, 12, ref, (float)(hash("w-gunner") | 2u << 16));
    assert(vehicles.v[slot].rider[2] == 2 && vehicles.v[slot].gunner == 5 && (gameplay.actors[4].ai_flags & GP_AI_SEATED));
    {
        float focus[3] = { 30.0f, -8.0f, g_floor_z }, seat_w[3];
        gameplay.tick++; vehicles_frame(1.0f / 30.0f, focus);
        vehicle_model_to_world(&vehicle_defs, &vehicles.v[slot], vehicle_seat_marker[0][0].pos, seat_w);
        assert(fabsf(gameplay.actors[3].pos[0] - seat_w[0]) < 1e-4f && fabsf(gameplay.actors[3].pos[2] - (seat_w[2] - VEHICLE_ACTOR_SEAT_DROP)) < 1e-4f);
        vehicle_op(CAMP_VEH_TELEPORT, 12, 1, 0);                             /* the vehicle moves: the riders go with it */
        points[1].pos[0] = 50.0f;
        vehicle_op(CAMP_VEH_TELEPORT, 12, 1, 0);
        gameplay.tick++; vehicles_frame(1.0f / 30.0f, focus);
        assert(fabsf(gameplay.actors[3].pos[0] - 50.0f) < 3.0f && fabsf(gameplay.actors[4].pos[0] - 50.0f) < 3.0f);
        points[1].pos[0] = 30.0f;
    }
    /* ai_free_units (vehicle_riders): the seated actors lose AI control, the player is no actor */
    ai_data.storage = (void *)&ai_data;
    vehicle_op(CAMP_VEH_FREE_RIDERS, 12, 0, 0);
    assert((ai_state.unit[0].flags & AI_U_FREE) && (ai_state.unit[1].flags & AI_U_FREE));
    {   /* the truck lands on the plane after the second teleport: the riders ride it down */
        float focus[3] = { 50.0f, -8.0f, g_floor_z };
        for (int i = 0; i < 200; i++) { gameplay.tick++; vehicles_frame(1.0f / 30.0f, focus); }
        float seat_w[3];
        vehicle_model_to_world(&vehicle_defs, &vehicles.v[slot], vehicle_seat_marker[0][2].pos, seat_w);
        assert(vehicles.v[slot].at_rest && fabsf(gameplay.actors[4].pos[2] - (seat_w[2] - VEHICLE_ACTOR_SEAT_DROP)) < 1e-3f && seat_w[2] < g_floor_z + 2.0f);
    }
    /* a rider that dies leaves the seat and the flag goes */
    gameplay.actors[3].state = GP_DEAD;
    { float focus[3] = { 30.0f, -8.0f, g_floor_z }; vehicles_frame(1.0f / 30.0f, focus); }
    assert(vehicles.v[slot].rider[0] == 0 && vehicles.v[slot].driver == -1 && !(gameplay.actors[3].ai_flags & GP_AI_SEATED) && (gameplay.actors[4].ai_flags & GP_AI_SEATED));
    /* unit_exit_vehicle of an actor: out of the seat, beside the vehicle, on the floor */
    vehicle_op(CAMP_VEH_EXIT, CAMP_VEH_ANY, ref, 1u << 16);   /* the dead one is not a living unit: the first living unit is the second actor */
    assert(vehicles.v[slot].rider[2] == 0 && vehicles.v[slot].gunner == -1 && !(gameplay.actors[4].ai_flags & GP_AI_SEATED));
    assert(fabsf(gameplay.actors[4].pos[2] - g_floor_z) < 0.3f);
    {
        float dx = gameplay.actors[4].pos[0] - vehicles.v[slot].com[0], dy = gameplay.actors[4].pos[1] - vehicles.v[slot].com[1];
        assert(dx * dx + dy * dy > 0.3f * 0.3f);                             /* not on top of the centre of mass */
    }
    vehicle_op(CAMP_VEH_EXIT, CAMP_VEH_ANY, ref, 1u << 16);                  /* not seated any more: nothing */
    /* the vehicle goes away under a rider: the flag is dropped */
    vehicle_op(CAMP_VEH_ENTER, 12, ref, (float)(hash("w-passenger") | 1u << 16));
    assert(gameplay.actors[4].ai_flags & GP_AI_SEATED);
    vehicle_destroy(&vehicles, slot);
    { float focus[3] = { 30.0f, -8.0f, g_floor_z }; vehicles_frame(1.0f / 30.0f, focus); }
    assert(!(gameplay.actors[4].ai_flags & GP_AI_SEATED));

    /* 7. unit_exit_vehicle of a vehicle that is its own unit (a cargo Warthog): a carried one is let go, a free one is untouched */
    reset();
    create_object(12, 1);
    vehicle_op(CAMP_VEH_EXIT, 12, CAMP_VEH_UNIT_SELF, 0);
    slot = vehicle_find_placement(&vehicles, jeep);
    assert(slot >= 0 && vehicles.v[slot].parent == 0);
    vehicles.v[slot].parent = 3; vehicles.v[slot].parent_seat = 1;
    vehicle_op(CAMP_VEH_EXIT, 12, CAMP_VEH_UNIT_SELF, 0);
    assert(vehicles.v[slot].parent == 0 && vehicles.v[slot].parent_seat == -1);

    /* 8. game_safe_to_save: a vehicle moving within 10 wu of a player on foot defers it, driving it does not */
    reset();
    create_object(12, 1);
    vehicles_reconcile();
    slot = vehicle_find_placement(&vehicles, jeep);
    {
        float focus[3] = { vehicles.v[slot].com[0], vehicles.v[slot].com[1], g_floor_z };
        for (int i = 0; i < 120; i++) { gameplay.tick++; vehicles_frame(1.0f / 30.0f, focus); }
        assert(vehicles.v[slot].at_rest);
        cam[0] = vehicles.v[slot].com[0] + 4.0f; cam[1] = vehicles.v[slot].com[1]; cam[2] = g_floor_z + 0.6f;
        assert(!vehicle_moving_near_player());                               /* parked */
        vehicles.v[slot].vel[0] = 0.1f;
        assert(vehicle_moving_near_player());                                /* moving beside the player on foot: deferred */
        cam[0] += 20.0f;
        assert(!vehicle_moving_near_player());                               /* ... but not from 20 wu away */
        cam[0] -= 20.0f;
        vehicle_op(CAMP_VEH_ENTER, 12, CAMP_VEH_UNIT_PLAYER, hash("w-driver"));
        assert(player_vehicle == slot && !vehicle_moving_near_player());     /* the player drives it: not deferred */
        player_vehicle = -1;                                                  /* (the harness frame is not run: only the rule) */
        assert(vehicle_moving_near_player());
        vehicles.v[slot].rider[0] = 0; vehicles.v[slot].driver = -1;
    }
    printf("0 failures\n");
    return 0;
}
'''


@unittest.skipUnless(CC, "host compiler unavailable")
class LevelGlueTests(unittest.TestCase):
    def test_script_ops_riders_and_the_save_rule_of_level_c(self):
        with tempfile.TemporaryDirectory() as folder:
            blob = Path(folder) / "warthog.bin"
            blob.write_bytes(ev.pack(json.loads(FIXTURE.read_text())))
            c = Path(folder) / "scripts.c"
            exe = Path(folder) / "scripts.exe"
            c.write_text(HARNESS)
            build = subprocess.run([CC, "-std=gnu17", "-O1", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-I", str(ROOT / "src"),
                                    "-I", str(ROOT / "third_party/sh4zam/include"), str(c), str(ROOT / "src/vehicle.c"), str(ROOT / "src/controls.c"), str(ROOT / "src/anim.c"),
                                    str(ROOT / "src/campaign.c"), str(ROOT / "third_party/sh4zam/source/sw/shz_xmtrx_sw.c"), "-o", str(exe), "-lm"],
                                   capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe), str(blob)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("0 failures", run.stdout)


class WiringSourceRules(unittest.TestCase):
    """level.c cannot be built on the host: the rules the wiring of the script ops must keep."""

    def test_events_predicates_and_the_save_rule_are_wired(self):
        events = tvd.function("campaign_events")
        self.assertLess(events.index("campaign_ack(&campaign,e.id)"), events.index("if(e.type==CAMP_VEHICLE) vehicle_script_event(&e);"))   # applied after the ack, like CAMP_OBJECT
        step = tvd.function("campaign_step")
        self.assertIn("campaign.vehicle_query=vehicle_campaign_query;", step)
        self.assertIn("vehicle_moving_near_player()", step)
        auto = tvd.function("autosave_frame")
        self.assertIn("&& !vehicle_moving_near_player()", auto)                  # the checkpoint request waits for the same rule the script predicate has
        self.assertIn("vehicles_reconcile();", tvd.function("vehicle_script_event"))
        self.assertIn("vehicle_riders_frame();", tvd.function("vehicles_frame"))
        self.assertIn("vehicle_player_request_exit();", tvd.function("vehicle_seated_input"))

    def test_math_is_sh4zam(self):
        for name in SCRIPT_FUNCTIONS + ("vehicle_player_request_exit",):
            body = tvd.function(name)
            self.assertIsNone(re.search(r"\b(sinf|cosf|sqrtf|atan2f|asinf|fmodf|powf|fabsf|fmaxf|fminf)\(", body), name)
        self.assertIn("shz_atan2f(v->forward[1], v->forward[0])", tvd.function("vehicle_riders_frame"))
        src = (ROOT / "src/vehicle.c").read_text()
        for name in ("vehicle_teleport", "vehicle_moving_near", "vehicle_bounding_centre"):
            body = re.search(rf"^[^\n(]*\b{name}\([^\n]*\)\s*\{{[ \t]*\n.*?^\}}", src, re.S | re.M).group()
            self.assertIsNone(re.search(r"\b(sinf|cosf|sqrtf|atan2f|asinf|fabsf)\(", body), name)

    def test_actor_seat_drop_matches_the_harness(self):
        self.assertIn("#define VEHICLE_ACTOR_SEAT_DROP 0.35f ", LEVEL)

    def test_the_package_version_did_not_change(self):
        """P-B5 only appends events and predicates: a v5 package stays loadable, so the a10 packages and their golden stay as they are"""
        self.assertIn("#define CAMPAIGN_VERSION 5u", (ROOT / "src/campaign.h").read_text())


if __name__ == "__main__":
    unittest.main()
