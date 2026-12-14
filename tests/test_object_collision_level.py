"""Scenery collision wiring in src/level.c: add_object_collision (copied out of level.c, run against stub objcoll
calls: kinds, coll tag lookup, hidden mirroring, hook install) and the load / BSP unload / map change call sites. The trace
itself is tests/object_collision_test.c. No baked assets needed."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def body(text, signature):
    start = text.index(signature)
    depth, i = 0, text.index("{", start)
    while True:
        depth += {"{": 1, "}": -1}.get(text[i], 0)
        i += 1
        if depth == 0:
            return text[start:i]


HARNESS = r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "collision.h"
#include "objcoll.h"
typedef struct { uint32_t tag; } model_t;
typedef struct { uint16_t model; uint8_t hidden, kind, absent, ff_terminal; float pos[3], r[9], scale; } placement_t;
static model_t models[2]={{100},{200}};
static placement_t placements[8];
static uint32_t placement_count;
static uint32_t scripted_object_count;   /* 0: no objects.bin, so the pak's own 'not automatic' list decides */
static void apply_scripted_objects(void) {}
static int extra_calls;
static coll_extra_fn extra_hook;
/* collision.h stand-ins: the real coll_set_extra is exercised by object_collision_test.c; here only who installs it. */
void coll_set_extra(coll_extra_fn fn) { extra_hook=fn;extra_calls++; }
static int loaded=1,built,added[8],hidden_set[8];
static unsigned count;
int objcoll_loaded(void) { return loaded; }
void objcoll_clear(void) { count=0;built=0;memset(added,0,sizeof(added));memset(hidden_set,0,sizeof(hidden_set)); }
int objcoll_find_model(uint32_t tag) { return tag==100?0:-1; }
/* the pak's 'not automatic' list: model 100 at x 50 (OpenCE object_new_from_scenario leaves it to a script) */
int objcoll_script_created(uint32_t tag,const float pos[3]) { return tag==100 && pos[0]==50; }
int objcoll_add(int entry,const float pos[3],const float r[9],float scale,int placement) {
    assert(entry==0 && pos==placements[placement].pos && r==placements[placement].r && scale==placements[placement].scale);
    added[placement]=1;return (int)count++;
}
void objcoll_set_hidden(int instance,int hidden) { assert(hidden==1);hidden_set[instance]=1; }
unsigned objcoll_count(void) { return count; }
int objcoll_build(void) { built=1;return 0; }
int objcoll_trace(const float a[3],const float b[3],float radius,coll_trace_t *t) { (void)a;(void)b;(void)radius;(void)t;return 0; }
static int shield_binds;   /* #142 shield_gens_bind: the shield walls are bound from the instances whenever the pak is loaded */
static void shield_gens_bind(void) { shield_binds++; }
static void mp_props_bind_level(void) {}   /* the multiplayer props: none here */
@FUNC@
int main(void) {
    /* .pl kinds (convert_placements.py): 0 scenery, 3 equipment, 5 machine, 6 control, 7 light fixture */
    static const uint8_t kinds[]={0,3,5,6,7,0,0,0};
    static const uint16_t which[]={0,0,0,0,0,1,0,0};
    for(unsigned i=0;i<8;i++) { placements[i].kind=kinds[i];placements[i].model=which[i];placements[i].scale=1; }
    placements[6].hidden=1;
    placements[7].pos[0]=50;   /* not automatic scenery: drawn, never solid (no object_create yet) */
    placement_count=8;
    add_object_collision();
    assert(added[0] && !added[1] && !added[2] && added[3] && added[4] && !added[5] && added[6]);   /* kinds 0/6/7, coll tag only */
    assert(!added[7]);
    assert(count==4 && built && extra_calls==1 && extra_hook==objcoll_trace);
    assert(shield_binds==1);   /* #142: once, after the build */
    assert(!hidden_set[0] && !hidden_set[1] && !hidden_set[2] && hidden_set[3]);   /* placement 6 = instance 3 */
    /* no pak: nothing added, hook untouched */
    loaded=0;extra_calls=0;extra_hook=NULL;
    add_object_collision();
    assert(count==0 && !built && !extra_calls && shield_binds==1);   /* no pak: no bind */
    /* pak but no placement with a coll tag: no grid, no hook */
    loaded=1;placement_count=2;placements[0].model=1;
    add_object_collision();
    assert(count==0 && !built && !extra_calls && shield_binds==2);   /* pak, no instance: bound (to none) */
    puts("ok");return 0;
}
'''


class ObjectCollisionLevelTests(unittest.TestCase):
    def level(self):
        return (ROOT / "src/level.c").read_text(encoding="utf8")

    def test_add_object_collision(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        func = body(self.level(), "static void add_object_collision(void)")
        with tempfile.TemporaryDirectory() as tmp:
            src, exe = Path(tmp) / "h.c", Path(tmp) / "h.exe"
            src.write_text(HARNESS.replace("@FUNC@", func), encoding="utf-8")
            build = subprocess.run([cc, "-std=gnu11", "-Wall", "-Werror", "-I", str(ROOT / "src"), "-o", str(exe), str(src)],
                                   capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("ok", run.stdout)

    def test_call_sites(self):
        src = self.level()
        self.assertIn('#include "objcoll.h"', src)
        unload = body(src, "static void unload_bsp(void) {")
        self.assertIn("coll_set_extra(NULL)", unload)
        self.assertIn("objcoll_clear()", unload)
        load = body(src, "static int load_models(const char *name) {")
        gate = load.index("if(campaign_mode && !cinema_mode)")
        add = body(src, "static void add_object_collision(void)")
        self.assertGreater(add.index("shield_gens_bind();"), add.index("objcoll_build()"))   # #142: generators bound after the grid
        self.assertGreater(load.index("add_object_collision();"), gate)   # gameplay only, after the door devices
        self.assertGreater(load.index("add_object_collision();"), load.index("add_door_boxes("))
        campaign = body(src, "int level_campaign(")
        self.assertIn('objcoll_load(map_file("campaign/objcoll.pak"))', campaign)
        self.assertLess(campaign.index('"campaign/doorcoll.pak"'), campaign.index('"campaign/objcoll.pak"'))
        self.assertIn("objcoll_free()", body(src, "static void level_set_map_folder(unsigned map, const char *folder) {"))   # level_set_map(map) = level_set_map_folder(map, NULL)


if __name__ == "__main__":
    unittest.main()
