"""One scenario object per .pl row (src/level.c assign_script_names, apply_scripted_objects).

OpenCE objects.c object_new_from_scenario makes one object of every scenario placement, so co-located placements of one model are separate
objects: the a10b bridge command display is machine 178 (unnamed, automatic, the display the x10 / x20 bridge shots show) plus x10_display
(machine 224) and x20_display (244), never created (objects.c:4081-4085). The port used to give every .pl row the FIRST objects.bin row of its kind,
model and place, so all three display rows became x10_display and were hidden. Now each named object claims the nearest free row (an exact one
first; a tie to the earlier object, then the earlier row). The Python mirror below runs the rule over the real a10 .pl files and objects.bin; the
C harness runs the very functions of level.c on the same rows and must agree.
"""
import json
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
A10 = ROOT / "assets_build/a10"
TOLERANCE = 0.001   # level.c SCRIPT_MATCH_DISTANCE2


def f32(value):
    return struct.unpack("<f", struct.pack("<f", value))[0]


def objects():
    data = (A10 / "campaign/objects.bin").read_bytes()
    assert data[:4] == b"DCOB"
    count = struct.unpack_from("<I", data, 4)[0]
    return [struct.unpack_from("<IIIfffI", data, 8 + 28 * i) for i in range(count)]


def model_names():
    return {int(m["tag"]): m["name"] for m in json.loads((A10 / "models.json").read_text(encoding="utf-8"))}


def static_rows(bsp, models):
    """(.pl row index, kind, model tag, position) of the rows level.c load_models keeps in campaign mode: bipeds (1) and vehicles (2) are
    skipped except the a10 cryotubes, which become machines (5); a row whose model is not in models.pak is skipped."""
    cryo = next((t for t, n in models.items() if n == "levels\\a10\\devices\\cryotube\\cryotube"), None)
    data = (A10 / f"bsp/{bsp}.pl").read_bytes()
    out = []
    for i in range(struct.unpack_from("<I", data, 4)[0]):
        tag, x, y, z = struct.unpack_from("<I3f", data, 8 + 48 * i)
        kind = data[8 + 48 * i + 28]
        cryo_unit = kind == 2 and tag == cryo
        if kind == 1 or (kind == 2 and not cryo_unit) or tag not in models:
            continue
        out.append((i, 5 if cryo_unit else kind, tag, (x, y, z)))
    return out


def distance2(a, b):
    return sum((f32(f32(a[k]) - f32(b[k]))) ** 2 for k in range(3))


def first_match(rows, objs):
    """The old rule: every row takes the first object of its kind, model and place (many to one)."""
    return {row: next((o[0] for o in objs if o[1] == kind and o[2] == tag and distance2(o[3:6], pos) <= TOLERANCE), -1)
            for row, kind, tag, pos in rows}


def one_to_one(rows, objs):
    """level.c assign_script_names: (distance, object, row) pairs within the tolerance, nearest first; each object and each row once."""
    pairs = sorted((distance2(o[3:6], pos), j, i) for j, o in enumerate(objs) for i, (_, kind, tag, pos) in enumerate(rows)
                   if o[1] == kind and o[2] == tag and distance2(o[3:6], pos) <= TOLERANCE)
    taken, out = set(), {row[0]: -1 for row in rows}
    for _, j, i in pairs:
        if j in taken or out[rows[i][0]] >= 0:
            continue
        taken.add(j)
        out[rows[i][0]] = objs[j][0]
    return out


# The rows whose object changes (bsp, .pl row) -> (old name, new name); '-' = no name (an unnamed placement, always there)
EXPECTED = {
    ("a10a", 26): ("looking_panel_center", "looking_panel_center_success"),
    ("a10a", 27): ("looking_panel_right", "looking_panel_right_success"),
    ("a10a", 28): ("looking_panel_left", "looking_panel_left_success"),
    ("a10a", 29): ("looking_panel_up", "looking_panel_up_success"),
    ("a10a", 30): ("looking_panel_down", "looking_panel_down_success"),
    ("a10a", 74): ("cryotube_1", "x10_tube"),   # cryotube_1 keeps row 72; x10_tube (cutscene only) was a second gameplay cryotube_1
    ("a10b", 41): ("pipe_x10", "pipe"),
    ("a10b", 44): ("x10_cortana_effect", "cortana_effect"),
    ("a10b", 144): ("x10_display", "-"),        # machine 178: the bridge command display, present
    ("a10b", 151): ("x10_display", "x20_display"),
    ("a10f", 9): ("looking_panel_center", "looking_panel_center_success"),
    ("a10f", 10): ("looking_panel_right", "looking_panel_right_success"),
    ("a10f", 11): ("looking_panel_left", "looking_panel_left_success"),
    ("a10f", 12): ("looking_panel_up", "looking_panel_up_success"),
    ("a10f", 13): ("looking_panel_down", "looking_panel_down_success"),
    ("a10f", 59): ("cryotube_1", "x10_tube"),
}


def have_assets():
    return (A10 / "campaign/objects.bin").exists() and (A10 / "campaign/inventory.json").exists() and (A10 / "models.json").exists()


class MirrorTests(unittest.TestCase):
    def setUp(self):
        if not have_assets():
            self.skipTest("a10 assets not built")
        self.names = [r["name"] for r in json.loads((A10 / "campaign/inventory.json").read_text(encoding="utf-8"))["object names"]]
        self.objs, self.models = objects(), model_names()
        self.bsps = sorted(p.stem for p in (A10 / "bsp").glob("*.pl"))

    def name(self, index):
        return self.names[index] if index >= 0 else "-"

    def test_the_rows_that_change(self):
        changed = {}
        for bsp in self.bsps:
            rows = static_rows(bsp, self.models)
            old, new = first_match(rows, self.objs), one_to_one(rows, self.objs)
            for row in old:
                if old[row] != new[row]:
                    changed[(bsp, row)] = (self.name(old[row]), self.name(new[row]))
        # The .pl row numbers move when the pinned editor profile adds or drops a placement (user data): compare per BSP what changes, not where.
        by_bsp = lambda d: sorted((k[0], v) for k, v in d.items())
        self.assertEqual(by_bsp(changed), by_bsp(EXPECTED))

    def test_every_object_has_at_most_one_row(self):
        for bsp in self.bsps:
            names = [n for n in one_to_one(static_rows(bsp, self.models), self.objs).values() if n >= 0]
            self.assertEqual(len(names), len(set(names)), bsp)

    def test_the_bridge_display_is_there(self):
        flags = {o[0]: o[6] for o in self.objs}
        new = one_to_one(static_rows("a10b", self.models), self.objs)
        # The .pl row numbers move when the pinned editor profile adds or drops a placement (a10b went from rows 144/146/151 to 135/137/142):
        # find the display rows by the name they get, and the unnamed bridge row relative to the first of them.
        displays = sorted(r for r, n in new.items() if n >= 0 and self.name(n) in ("x10_display", "x20_display"))
        self.assertEqual({self.name(new[r]) for r in displays}, {"x10_display", "x20_display"})
        self.assertEqual(new[displays[0] - 2], -1)                           # no name: never absent
        self.assertTrue(all(flags[new[r]] & 1 for r in displays))             # not automatic, never created: absent, as in OpenCE


HARNESS = r'''
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define LIFTPAIR_WHY(w) ((void)0)   /* level.c #86 #87: the SERIAL_VERBOSE lift-pair reason; the release value */
typedef struct { uint32_t tag; } model_t;
typedef struct { uint16_t model; int16_t device, script_name; uint8_t hidden, kind, absent, script_manual; float pos[3]; } placement_t;
typedef struct { uint32_t name, kind, model_tag; float pos[3]; uint32_t flags; } scripted_object_t;
typedef struct { int unused; } campaign_t;
static campaign_t campaign;
static int devices;
static model_t models[4096];
static placement_t placements[4096];
static uint32_t placement_count, static_placement_count, model_count;
static scripted_object_t scripted_objects[4096];
static uint32_t scripted_object_count;
static int campaign_mode = 1;
static uint8_t created[65536];
static int hidden_calls;
static int campaign_object_alive(const campaign_t *c, uint32_t name, int initially) { (void)c; return created[name & 0xffff] ? 1 : initially; }
static void placed_bodies_sync(int now) { (void)now; }
static void stuck_watch_placements(void) {}   /* level.c: the VERBOSE x10 dressing log of her a10 stuck hunt; not under test */
static void objcoll_set_hidden_by_placement(int placement, int hidden) { (void)placement; (void)hidden; hidden_calls++; }
static void devices_set_absent(int *d, unsigned device, int absent) { (void)d; (void)device; (void)absent; }
static int32_t a10_hatch_bank_rows[2] = { -1, -1 };   /* level.c #121: the a10 hatch bank rows kept out; never on the host's rows */
static int a10_hatch_bank(const placement_t *p) { (void)p; return 0; }
@FUNCS@
int main(void) {
    /* stdin: object count, then "name kind tag x y z flags"; row count, then "kind tag x y z"; then names a script created */
    uint32_t n;
    if (scanf("%u", &n) != 1) return 2;
    for (uint32_t i = 0; i < n; ++i) {
        scripted_object_t *o = &scripted_objects[i];
        if (scanf("%u %u %u %f %f %f %u", &o->name, &o->kind, &o->model_tag, &o->pos[0], &o->pos[1], &o->pos[2], &o->flags) != 7) return 2;
    }
    scripted_object_count = n;
    if (scanf("%u", &n) != 1) return 2;
    for (uint32_t i = 0; i < n; ++i) {
        placement_t *p = &placements[i];
        unsigned kind, tag;
        if (scanf("%u %u %f %f %f", &kind, &tag, &p->pos[0], &p->pos[1], &p->pos[2]) != 5) return 2;
        uint32_t m = 0;
        while (m < model_count && models[m].tag != tag) ++m;
        if (m == model_count) models[model_count++].tag = tag;
        p->model = (uint16_t)m; p->kind = (uint8_t)kind; p->device = -1;
    }
    placement_count = static_placement_count = n;
    unsigned name;
    while (scanf("%u", &name) == 1) created[name & 0xffff] = 1;
    assign_script_names(placement_count);
    apply_scripted_objects();
    for (uint32_t i = 0; i < placement_count; ++i) printf("%d %u %u\n", placements[i].script_name, placements[i].script_manual, placements[i].absent);
    return 0;
}
'''


def body(text, head):
    start = text.index(head)
    depth, i = 0, text.index("{", start)
    while True:
        depth += {"{": 1, "}": -1}.get(text[i], 0)
        i += 1
        if depth == 0:
            return text[start:i]


class LevelHarnessTests(unittest.TestCase):
    def setUp(self):
        self.cc = shutil.which(os.environ.get("CC", "gcc"))
        if not self.cc:
            self.skipTest("host gcc unavailable")
        source = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.source = source
        define = re.search(r"^#define SCRIPT_MATCH_DISTANCE2 .*$", source, re.M).group()
        pair = re.search(r"^typedef struct \{ float d; uint16_t object, row; \} script_pair_t;$", source, re.M).group()
        funcs = "\n".join([define, pair, body(source, "static int script_pair_order("), body(source, "static void assign_script_names("),
                           body(source, "static void apply_scripted_objects(void) {")])
        self.tmp = tempfile.TemporaryDirectory()
        src, self.exe = Path(self.tmp.name) / "h.c", Path(self.tmp.name) / "h.exe"
        src.write_text(HARNESS.replace("@FUNCS@", funcs), encoding="utf-8")
        build = subprocess.run([self.cc, "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", "-o", str(self.exe), str(src)], capture_output=True, text=True)
        self.assertEqual(build.returncode, 0, build.stderr)

    def tearDown(self):
        self.tmp.cleanup()

    def run_harness(self, objs, rows, created=()):
        lines = [str(len(objs))] + [" ".join(repr(float(v)) if isinstance(v, float) else str(v) for v in o) for o in objs]
        lines += [str(len(rows))] + [f"{kind} {tag} {pos[0]!r} {pos[1]!r} {pos[2]!r}" for kind, tag, pos in rows]
        lines += [str(c) for c in created]
        run = subprocess.run([str(self.exe)], input="\n".join(lines) + "\n", capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stderr)
        return [tuple(int(v) for v in line.split()) for line in run.stdout.split("\n") if line.strip()]

    def test_synthetic(self):
        # three rows of model 9 at one place (the display), objects 224 / 244 there (not automatic), 300 (automatic) 0.02 wu off row 3
        objs = [(224, 5, 9, 1.0, 2.0, 3.0, 1), (244, 5, 9, 1.0, 2.0, 3.0, 1), (300, 5, 9, 5.02, 0.0, 0.0, 0), (301, 5, 9, 5.0, 0.0, 0.0, 1)]
        rows = [(5, 9, (1.0, 2.0, 3.0)), (5, 9, (1.0, 2.0, 3.0)), (5, 9, (1.0, 2.0, 3.0)), (5, 9, (5.0, 0.0, 0.0)), (0, 9, (1.0, 2.0, 3.0))]
        out = self.run_harness(objs, rows)
        self.assertEqual([o[0] for o in out], [224, 244, -1, 301, -1])   # the exact 301 takes row 3; 300 finds no free row; kind 0 matches nothing
        self.assertEqual([o[2] for o in out], [1, 1, 0, 1, 0])           # not created: absent; unnamed: present
        out = self.run_harness(objs, rows, created=(244,))
        self.assertEqual([o[2] for o in out], [1, 0, 0, 1, 0])

    def test_real_rows_match_the_mirror(self):
        if not have_assets():
            self.skipTest("a10 assets not built")
        objs, models = objects(), model_names()
        for bsp in sorted(p.stem for p in (A10 / "bsp").glob("*.pl")):
            rows = static_rows(bsp, models)
            out = self.run_harness(objs, [(kind, tag, pos) for _, kind, tag, pos in rows])
            mirror = one_to_one(rows, objs)
            self.assertEqual([o[0] for o in out], [mirror[r[0]] for r in rows], bsp)

    def test_wiring(self):
        load = body(self.source, "static int load_models(const char *name) {")
        self.assertIn("assign_script_names(placement_count);", load)
        self.assertLess(load.index("assign_script_names(placement_count);"), load.index("add_object_collision();"))
        self.assertIn("p->script_name=-1;", load)
        self.assertIn("device_taken[best->object_name]=1;", load)   # one row per device
        self.assertIn("pass==0 && d->object_name!=(uint32_t)p->script_name", load)
        self.assertNotIn("scripted_object_for_placement", self.source)
        apply = body(self.source, "static void apply_scripted_objects(void) {")
        self.assertNotIn("scripted_objects[", apply)   # reads the row's own name, never re-matches


if __name__ == "__main__":
    unittest.main()
