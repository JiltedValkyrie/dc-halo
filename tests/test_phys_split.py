"""The "Collision + physics" phase split by caller (src/phys_split.h, the PHYSDIAG serial line, docs/archive/build/PROFILING.md) and the one-shot material answer world_trace_n
keeps for world_trace_m (level.c trace_nm: OpenCE collision_test_vector returns the plane and the material from one test). tests/phys_split_test.c does the
C part with the host gcc; the rest checks the wiring in level.c."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def text(path):
    return (ROOT / path).read_text(encoding="utf-8", errors="replace")


def body(source, head):
    start = source.index(head)
    while "{" not in source[start:source.index("\n", start)]:   # a forward declaration: the definition (its brace on the same line) comes later
        start = source.index(head, start + 1)
    return source[start:source.index("\n}\n", start)]


class PhysSplit(unittest.TestCase):
    def test_header(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "phys_split_test.exe"
            subprocess.run([cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/phys_split_test.c"), "-o", str(exe)], check=True)
            result = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("phys_split_test: ok", result.stdout)


class Wiring(unittest.TestCase):
    def setUp(self):
        self.level = text("src/level.c")

    def test_every_physics_site_names_its_part(self):
        # every switch into FP_PHYSICS also switches the split, so its parts add up to the phase
        self.assertNotRegex(self.level, r"PROFILE_JOB\(FP_PHYSICS, [a-z]")   # PHYS_JOB instead
        plain = re.findall(r"frame_profile_enter\(&frame_profile,FP_PHYSICS,t0\);(PHYS_ENTER\((?:PS_)?\w+,t0\))?", self.level)   # TRACE_MARK_BEGIN (F-PERF-MARKS) holds the four traces' pair with the part as its parameter
        self.assertTrue(plain)
        self.assertTrue(all(plain), "a frame_profile_enter(FP_PHYSICS) site without PHYS_ENTER")
        # #50: PS_PLAYER keeps the blocked answer for the PMOVE row
        for part, site in (("PS_PLAYER", "pm_blocked = player_walk_bip(feet"), ("PS_DEVICES", "devices_update(&devices"), ("PS_VEHICLES", "vehicles_frame(dt,feet)"),
                           ("PS_SETTLE", "actor_settle()")):
            self.assertIn("PHYS_JOB(%s, %s" % (part, site), self.level)
        for head, part in (("static float world_trace(", "PS_TRACE"), ("static float world_trace_sight(", "PS_SIGHT"), ("static float world_trace_n(", "PS_TRACE"),
                           ("static float world_trace_m(", "PS_TRACE"), ("static int actor_move(", "PS_MOVE"), ("static int actor_move_slot(", "PS_WALK"),
                           ("static void corpse_move(", "PS_CORPSE"), ("static float ai_body_trace_for(", "PS_PROBE")):
            fn = body(self.level, head)
            if head.startswith("static float world_trace"):   # TRACE_MARK_BEGIN / END (PERF_MARKS) wrap the four world traces: PHYS_ENTER and PHYS_LEAVE inside
                self.assertIn("TRACE_MARK_BEGIN(%s);" % part, fn)
                self.assertEqual(fn.count("TRACE_MARK_BEGIN("), fn.count("TRACE_MARK_END("), head)
                continue
            self.assertIn("PHYS_ENTER(%s," % part, fn)
            self.assertEqual(fn.count("PHYS_ENTER("), fn.count("PHYS_LEAVE("), head)

    def test_physdiag_line(self):
        fn = body(self.level, "static void physdiag_frame(int fresh) {")
        self.assertIn('"PHYSDIAG map %d cinema %d %s | mover resets/fr %.2f player steps/fr %.2f moves/fr %.2f\\n"', fn)
        self.assertIn("if (DEV_OVERLAYS && (CAMDIAG || show_stats >= 2))", fn)   # the CAMDIAG tick's gate: VERBOSE or higher
        self.assertIn("physdiag_frame(since_start == 1);", body(self.level, "static int camdiag_frame(uint64_t frame_us) {"))

    def test_docs_name_the_real_function_and_count(self):
        """Review fix (2026-10-29): the header names the function that prints the line, and docs/archive/build/PROFILING.md says what n counts (the resume into a caller after a
        nested part is an entry too; tests/phys_split_test.c pins walk == 2 for one walk step with one trace inside)."""
        header = text("src/phys_split.h")
        self.assertNotIn("physdiag_print", header)
        self.assertIn("level.c physdiag_frame", header)
        self.assertIn("the return into a caller after a nested part included", header)
        if (ROOT / "docs/archive/build/PROFILING.md").exists():
            profiling = text("docs/archive/build/PROFILING.md")
            self.assertIn("the return into a caller after a nested part is an entry too", profiling)
            self.assertIn("counts 3 walk and 2 trace entries", profiling)

    def test_material_answer_is_one_shot_and_exact(self):
        n = body(self.level, "static float world_trace_n(")
        m = body(self.level, "static float world_trace_m(")
        self.assertIn("devices_trace_hit(&devices,a,b,radius,dn,&id)", n)   # the same sweep world_trace_m makes, with the panel's id
        self.assertIn("trace_nm.valid=door || t.fraction<1;", n)              # kept only for a hit: find_hit asks world_trace_m only then
        self.assertIn("trace_nm.material=door ? COLL_MATERIAL_NONE : t.material;", n)
        self.assertIn("radius==trace_nm.radius && !memcmp(a,trace_nm.a,12) && !memcmp(b,trace_nm.b,12)", m)
        self.assertLess(m.index("trace_nm.valid=0;"), m.index("return trace_nm.fraction;"))   # taken once
        self.assertEqual(m.count("trace_nm.valid=0;"), 2)                                       # and dropped on any other segment
        # the traced path of world_trace_m is unchanged
        self.assertIn("if(f<t.fraction) { *material=COLL_MATERIAL_NONE;*device=id;return f; }", m)
        self.assertIn("*material=t.fraction<1 ? t.material : COLL_MATERIAL_NONE;*device=-1;", m)
        # gameplay.c asks for the material right after the hit, on the same two points
        gp = text("src/gameplay.c")
        hit = gp[gp.index("fraction = world->trace_n(world->user, from, to, radius, n);"):]
        hit = hit[:hit.index("float nl = length2(n);")]
        self.assertIn("world->trace_m(world->user, from, to, radius, &m, &device);", hit)

    def test_material_answer_equals_a_second_trace(self):
        """level.c's trace_nm block itself, over stub sweeps whose answers depend on the segment: after world_trace_n, world_trace_m of the same segment
        answers what a fresh trace answers (BSP hit, door hit, miss), and a different segment is traced, not taken from the memo."""
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        start = self.level.index("static struct { float a[3], b[3], radius, fraction; unsigned material; int device, valid; } trace_nm;")
        block = self.level[start:]
        block = block[:block.index("\n}\n", block.index("static float world_trace_m(")) + 3]
        harness = HARNESS.replace("%(block)s", block)
        with tempfile.TemporaryDirectory() as directory:
            src, exe = Path(directory) / "trace_nm.c", Path(directory) / "trace_nm.exe"
            src.write_text(harness, encoding="utf-8")
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", str(src), "-o", str(exe)], check=True)
            result = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("trace_nm: ok", result.stdout)


class CollisionIgnoresRenderTier(unittest.TestCase):
    """Her ruling (2026-10-29): collision never changes with the render tier (OBJECT DETAIL, FRAME FAR, DYNAMIC draw distance, far / card / impostor geometry, the
    a10 door swaps). OpenCE keeps one collision model per object whatever its render LOD (physics/collisions.c tests object_definition collision_model; render
    LODs live in the gbxmodel). Every collision shape is built once at load from its own pak (objcoll.pak, doorcoll.pak, vehcoll.pak, bodymesh.bin, the .dcm)
    and posed by the simulation only; nothing that picks a render tier touches it. Pinned by source: the collision modules and level.c's collision
    builders and queries read no render tier state."""
    TIER = re.compile(r"\b(draw_scale|model_far|card_far|far_gameplay|frame_far\w*|actor_tris_low|balanced_far|far_lighter|ff_low_far|door_far\w*|door_open_hidden|"
                      r"door_airlock_hidden|machine_card|object_detail\w*|char_floor|character_floor|impostor\w*|xfar\w*|lod\w*|LOD\w*|tier\w*)\b")

    def test_collision_modules_read_no_render_tier(self):
        for path in ("src/collision.c", "src/objcoll.c", "src/vehcoll.c", "src/bipmove.c", "src/actor_mover.c", "src/devices.c", "src/body_mesh.c"):
            source = re.sub(r"/\*.*?\*/|//[^\n]*", "", text(path), flags=re.S)   # code only
            self.assertIsNone(self.TIER.search(source), path)

    def test_level_collision_builders_read_no_render_tier(self):
        level = text("src/level.c")
        for head in ("static void add_object_collision(void) {", "static void devices_refresh_poses(int all) {", "static int body_test_slot(",
                     "static int level_objects_gather(", "static float world_trace(", "static float world_trace_sight(", "static float world_trace_n(",
                     "static float world_trace_m(", "static int bip_step(", "static int bip_probe(", "static float bip_world_clip(", "static float player_clip(",
                     "static int move_body(", "static unsigned region_permutation("):
            fn = re.sub(r"/\*.*?\*/", "", body(level, head), flags=re.S)
            self.assertIsNone(self.TIER.search(fn), head)
        # the shapes are made at load only: the instance table and the device boxes are filled from load_models' BSP setup, never from a draw
        self.assertEqual(level.count("add_object_collision();"), 1)
        self.assertEqual(level.count("objcoll_add("), 2)   # the scenery at load, FIREFIGHT's props at arena build
        # the actor's struck-material test uses the actor's own model row (its tag), never a tier's mesh
        self.assertIn("if (!m->data || m->tag != b.model_tag", body(level, "static int body_test_slot("))


HARNESS = r'''
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define COLL_MATERIAL_NONE 0xFFu
typedef struct { float fraction, normal[3]; unsigned material; } coll_trace_t;
static int frame_profile, devices, traces;
enum { FP_PHYSICS = 1, PS_TRACE = 9 };
static uint64_t timer_us_gettime64(void) { return 0; }
static unsigned frame_profile_enter(int *p, unsigned job, uint64_t t) { (void)p; (void)t; return job; }
#define PHYS_ENTER(part, now) unsigned saved_part = (part)
#define PHYS_LEAVE(now) ((void)saved_part, (void)(now))
#define TRACE_MARK_BEGIN(part) uint64_t t0 = timer_us_gettime64(); unsigned job = frame_profile_enter(&frame_profile, FP_PHYSICS, t0); PHYS_ENTER(part, t0)
#define TRACE_MARK_END() t0 = timer_us_gettime64(); PHYS_LEAVE(t0); frame_profile_enter(&frame_profile, job, t0)
/* the world: the BSP is hit when b[0] > 1 (at 1/b[0], material from b[1]), a door when b[2] > 1 (at 0.5 / b[2], id 7) */
static int coll_trace(const float a[3], const float b[3], float radius, coll_trace_t *t) {
    (void)a; (void)radius; traces++;
    memset(t, 0, sizeof(*t)); t->fraction = 1.0f; t->material = 0x55u;
    if (b[0] > 1.0f) { t->fraction = 1.0f / b[0]; t->material = (unsigned)b[1]; t->normal[2] = 1.0f; }
    return t->fraction < 1.0f;
}
static float devices_trace_hit(const int *d, const float a[3], const float b[3], float radius, float n[3], int *id) {
    (void)d; (void)a; (void)radius;
    if (b[2] > 1.0f) { n[0] = 1.0f; n[1] = n[2] = 0.0f; *id = 7; return 0.5f / b[2]; }
    *id = -1; return 1.0f;
}
%(block)s
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
int main(void) {
    const float a[3] = { 0, 0, 0 };
    const float cases[4][3] = { { 4, 3, 0 }, { 4, 3, 8 }, { 1.5f, 2, 1.2f }, { 0.5f, 3, 0.5f } };   /* BSP nearer, door nearer, both (BSP nearer), a miss */
    for (int i = 0; i < 4; i++) {
        unsigned fresh_m, memo_m; int fresh_d, memo_d; float n[3];
        trace_nm.valid = 0;
        float fresh = world_trace_m(NULL, a, cases[i], 0.1f, &fresh_m, &fresh_d);
        float hit = world_trace_n(NULL, a, cases[i], 0.1f, n);
        int before = traces;
        float memo = world_trace_m(NULL, a, cases[i], 0.1f, &memo_m, &memo_d);
        CHECK(memo == fresh && memo_m == fresh_m && memo_d == fresh_d);
        CHECK(traces == before + (hit < 1.0f ? 0 : 1));   /* a hit is answered from the memo, a miss is traced (find_hit never asks then) */
        CHECK(!trace_nm.valid);                              /* one shot */
    }
    /* a different segment after world_trace_n is traced, and the memo is gone */
    float n[3]; unsigned m; int d;
    world_trace_n(NULL, a, cases[0], 0.1f, n);
    int before = traces;
    world_trace_m(NULL, a, cases[1], 0.1f, &m, &d);
    CHECK(traces == before + 1 && d == 7 && m == COLL_MATERIAL_NONE && !trace_nm.valid);
    world_trace_n(NULL, a, cases[0], 0.1f, n);
    before = traces;
    world_trace_m(NULL, a, cases[0], 0.2f, &m, &d);   /* another radius */
    CHECK(traces == before + 1);
    if (fails) return 1;
    printf("trace_nm: ok\n");
    return 0;
}
'''


if __name__ == "__main__":
    unittest.main()
