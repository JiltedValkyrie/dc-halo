"""Object nav points (work item C): level.c nav_object_position copied out of level.c (level.c does not build on the host) and run against stubs of the
vehicle table and the objects.bin table, plus wiring checks on the HUD loop. OpenCE: interface/hud_nav_points.c :506 (activate), :565 (deactivate),
:934-945 / :1020-1040 (position = object_get_bounding_sphere centre, plus the script's z offset), :661-663 (the target itself does not occlude)."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


def level():
    return (ROOT / "src/level.c").read_text(encoding="utf8").replace("\r\n", "\n")


def function(text, signature):
    start = text.index(signature)
    depth, i = 0, text.index("{", start)
    while True:
        depth += {"{": 1, "}": -1}.get(text[i], 0)
        i += 1
        if depth == 0:
            return text[start:i]


HARNESS = r"""
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "campaign.h"
typedef struct { int dummy; } vehicle_defs_t;
typedef struct { float c[3]; } vehicle_t;
typedef struct { vehicle_t v[4]; } vehicles_t;
typedef struct { uint32_t name, kind, model_tag; float pos[3]; uint32_t flags; } scripted_object_t;
static vehicle_defs_t vehicle_defs; static vehicles_t vehicles; static campaign_t campaign;
static scripted_object_t table[4]; static scripted_object_t *scripted_objects = table; static uint32_t scripted_object_count = 4;
static int vehicle_slot_of_name(uint32_t name) { return name == 12 ? 2 : -1; }
static void vehicle_bounding_centre(const vehicle_defs_t *d, const vehicle_t *v, float out[3]) { (void)d; memcpy(out, v->c, 12); }
%s
static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL line %%d: %%s\n", __LINE__, #x); ++failures; } } while (0)
int main(void) {
    float p[3] = { 0, 0, 0 };
    vehicles.v[2].c[0] = 1; vehicles.v[2].c[1] = 2; vehicles.v[2].c[2] = 3;
    table[0] = (scripted_object_t){ 20, 0, 0, { 4, 5, 6 }, 0 };        /* automatic scenery */
    table[1] = (scripted_object_t){ 21, 0, 0, { 7, 8, 9 }, 1 };        /* not automatic: a script must create it */
    table[2] = (scripted_object_t){ 22, 1, 0, { 1, 1, 1 }, 2 };        /* a placed-dead body */
    table[3] = (scripted_object_t){ 12, 0, 0, { 9, 9, 9 }, 0 };        /* a vehicle name also in the table: the vehicle table wins */
    CHECK(nav_object_position(12, p) && p[0] == 1 && p[1] == 2 && p[2] == 3);
    CHECK(nav_object_position(20, p) && p[0] == 4 && p[1] == 5 && p[2] == 6);
    CHECK(!nav_object_position(21, p));                                 /* not automatic and not created yet */
    campaign.pending = (campaign_event_t){ 1, CAMP_OBJECT, 21, CAMP_OBJECT_CREATE, 0 }; campaign.pending_track = CAMPAIGN_NONE; campaign.pending_valid = 1;
    CHECK(campaign_ack(&campaign, 1) == 0);
    CHECK(nav_object_position(21, p) && p[0] == 7 && p[1] == 8 && p[2] == 9);
    campaign.pending = (campaign_event_t){ 2, CAMP_OBJECT, 20, CAMP_OBJECT_DESTROY, 0 }; campaign.pending_valid = 1;
    CHECK(campaign_ack(&campaign, 2) == 0);
    CHECK(!nav_object_position(20, p));                                 /* destroyed by a script: no nav point is drawn */
    CHECK(!nav_object_position(22, p));                                 /* a dead object: hud_update_nav_point_local_player :1026 drops it */
    CHECK(!nav_object_position(99, p));                                 /* nothing of that name */
    return failures ? 1 : 0;
}
"""


class NavObjectTests(unittest.TestCase):
    def test_nav_object_position_against_stubs(self):
        if not CC:
            self.skipTest("host gcc unavailable")
        text = level()
        helper = function(text, "static int nav_object_position(uint32_t name, float pos[3])")
        campaign_c = (ROOT / "src/campaign.c").read_text(encoding="utf8")
        self.assertIn("int campaign_object_alive(", campaign_c)
        body = HARNESS
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "t.c"
            src.write_text(body % helper, encoding="utf8")
            exe = Path(tmp) / "t.exe"
            subprocess.run([CC, "-std=gnu17", "-O1", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(src), str(ROOT / "src/campaign.c"), "-lm",
                            "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True, cwd=ROOT)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)

    def test_hud_loop_wiring(self):
        text = level()
        hud = function(text, "static void draw_weapon_effects(void)")
        self.assertIn("nav->flag & CAMP_NAV_OBJECT", hud)
        self.assertIn("nav_object_position(nav->flag & ~CAMP_NAV_OBJECT, where)", hud)
        self.assertIn("campaign.points[nav->flag].pos", hud)               # the flag kind is unchanged
        self.assertIn("np->pos[2] += nav->z;", hud)                       # position.z += nav_point->z_offset for both kinds (:961, :1057)
        # an object index never reaches the flag table
        self.assertLess(hud.index("nav->flag & CAMP_NAV_OBJECT"), hud.index("nav->flag >= campaign.point_count"))
        helper = function(text, "static int nav_object_position(uint32_t name, float pos[3])")
        self.assertIn("vehicle_slot_of_name(name)", helper)
        self.assertIn("vehicle_bounding_centre(", helper)                 # object_get_bounding_sphere's centre, the volume tests' point
        self.assertIn("scripted_objects", helper)

    def test_header_and_loader_agree_with_the_compiler(self):
        header = (ROOT / "src/campaign.h").read_text(encoding="utf8")
        self.assertIn("#define CAMP_NAV_OBJECT 0x80000000u", header)
        loader = (ROOT / "src/campaign.c").read_text(encoding="utf8")
        self.assertIn("(in->b&~CAMP_NAV_OBJECT)>=CAMPAIGN_MAX_OBJECTS", loader)   # an object nav event is range checked as an object name, not as a flag


if __name__ == "__main__":
    unittest.main()
