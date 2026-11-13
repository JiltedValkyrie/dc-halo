"""Vehicle lights (src/level.c draw_vehicle_lights, vlight_glow, vlight_glow_row, docs/archive/feature/VEHICLES.md "Vehicle lights"): the Warthog's tail lights burn on
the brake flag, its headlights on the driver's seat power through the Chief flashlight's automatic switch; the flare strength is OpenCE's
rasterizer_lights.c :984-994 rule. Source pins, plus host runs of the flare strength (vlight_strength) and of the B1 instance loop (vlight_glow
over a fake marker table). The vehicle tag data itself is NOT read here (the marker indices come from tools/assets/export_vehicles.py and are not checked)."""
from pathlib import Path
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8")


def host_gcc():
    """A real gcc: MINGW_BIN (env, then config/config.local; the tools/cc_shim order), else gcc on PATH. No gcc at all is an error, not a skip."""
    bin_dir = os.environ.get("MINGW_BIN")
    cfg = ROOT / "config" / "config.local"
    if not bin_dir and cfg.is_file():
        for line in cfg.read_text(encoding="utf-8", errors="replace").splitlines():
            if line.startswith("MINGW_BIN="):
                bin_dir = line.split("=", 1)[1].strip() or None
    if bin_dir:
        for name in ("gcc.exe", "gcc"):
            if (Path(bin_dir) / name).is_file():
                return str(Path(bin_dir) / name)
    found = shutil.which("gcc")
    if found:
        return found
    raise AssertionError("no host gcc: set MINGW_BIN in config/config.local")


def function(name):
    m = re.search(r"^static [^\n]*\b" + name + r"\([^\n]*\{\n", LEVEL, re.M)
    assert m, name
    depth, i = 1, m.end()
    while depth:
        depth += {"{": 1, "}": -1}.get(LEVEL[i], 0)
        i += 1
    return LEVEL[m.start():i]


class Wiring(unittest.TestCase):
    def test_tail_lights_are_the_brake_flag(self):
        body = function("draw_vehicle_lights")
        self.assertIn("const float tail = (t->marker_taillight >= 0 && (v->flags & VEH_F_BRAKE)) ? 1.0f : 0.0f;", body)
        self.assertIn("vlight_glow(v, &vp, t->marker_taillight, -1.0f, VLIGHT_TAIL_NEAR, VLIGHT_TAIL_FAR, tail, tail_rgb, 0);", body)

    def test_headlights_follow_seat_power_and_the_flashlight_switch(self):
        body = function("draw_vehicle_lights")
        self.assertIn("const float seat = v->seat_power[0] < 0.0f ? 0.0f : v->seat_power[0] > 1.0f ? 1.0f : v->seat_power[0];", body)
        self.assertNotIn("head_power", body)   # b5: the Warthog lamps are the player's switch (vlamps_tick), no AUTO luminance rule
        self.assertIn("const float head = (t->marker_headlight >= 0 && vlamp_power[slot] > 0.0f) ? seat * vlamp_power[slot] : 0.0f;", body)
        self.assertIn("vlight_glow(v, &vp, t->marker_headlight, 1.0f, VLIGHT_HEAD_NEAR, VLIGHT_HEAD_FAR, head, head_rgb, 1);", body)

    def test_no_cinema_gate_and_drawn_in_the_translucent_pass(self):
        """B2: no cinema_mode gate. A baked cutscene loads no vehicle models (vehicle_models_load is inside load_models'
        `campaign_mode && !cinema_mode` block; load_models sets vehicle_model[] to -1 first), so vlight_glow draws nothing there."""
        self.assertNotIn("cinema_mode", function("draw_vehicle_lights"))
        load = function("load_models")
        self.assertLess(load.index("if(campaign_mode && !cinema_mode) {"), load.index("vehicle_models_load(pakf,table,mcount,loaded_as);"))
        self.assertIn("for (int i = 0; i < VEHICLE_TYPES_MAX; i++) vehicle_model[i] = -1;", load)
        self.assertRegex(LEVEL, r"if \(translucent\) \{[\s\S]{0,1500}draw_vehicle_lights\(\)")

    def test_openence_fade_constants(self):
        for name, value in (("HEAD_NEAR", "3.0f"), ("HEAD_FAR", "6.0f"), ("TAIL_NEAR", "4.0f"), ("TAIL_FAR", "50.0f")):
            self.assertRegex(LEVEL, r"#define VLIGHT_%s %s" % (name, re.escape(value)))

    def test_port_constants_are_labelled(self):
        """B2: VLIGHT_LIFT / HALF / HALF_PER_WU are port constants, not lens-tag values; the comment says so."""
        for name in ("LIFT", "HALF", "HALF_PER_WU"):
            self.assertRegex(LEVEL, r"#define VLIGHT_%s [0-9.]+f\s+/\* PORT:" % name)

    def test_colour_packing_and_lift_sign(self):
        body = function("vlight_glow_row")
        self.assertIn("vlight_light_draw(c, way > 0.0f, power, rgb);", body)
        light = function("vlight_light_draw")   # HEADLT / TAILLT knobs (her ask 2026-10-30), the game's values by default
        self.assertIn("vlight_halo(c, half, col, level);", light)   # the SH4DER-CORE halo, not the flash-sprite quad (her ask 2026-10-29)
        halo = function("vlight_halo")
        self.assertIn("sh4der_bloom_disc_feather(xyz, lv, c, radius, vlight_feather, eye, 1.0f, rim);", halo)
        self.assertIn("sh4der_ramp_colours(rgb, 0.0f, edge, core);", halo)
        self.assertIn("pvr_prim(&sh4der_header, sizeof(sh4der_header));", halo)   # untextured, additive, depth tested, no depth write
        self.assertIn("if (verts_left <= 12 + VLIGHT_HALO_VERTS(rim)) return;", halo)   # the shared vertex budget
        self.assertIn("verts_left = verts_left > n ? verts_left - n : 0;", halo)   # #177 R4: two strips, 3 rim + 2 vertices
        self.assertNotIn("sh4der_bloom_disc_feather_tris(", halo)
        self.assertNotIn("glow_quad(", body)
        self.assertRegex(LEVEL, r"head_rgb\[3\] = \{ 1\.0f, 0\.93f, 0\.75f \}")   # warm white headlights
        self.assertRegex(LEVEL, r"tail_rgb\[3\] = \{ 0\.992f, 0\.090f, 0\.114f \}")   # red taillights (the light tag colour)
        self.assertRegex(LEVEL, r"#define VLIGHT_RIM 6"+chr(92)+"b")
        # the glow stands out of the body along the lamp's way: +1 headlights (forward), -1 taillights (backward)
        self.assertIn("vp->r[3 * k] * (p[0] + way * VLIGHT_LIFT)", body)
        self.assertIn("const float level = power * vlight_strength(c[2], near_fade, far_fade) * lamp_knob(GH_LP_CAR_LV) * lamp_knob(b + o + 2) * lamp_knob(b + o + 3);", light)
        self.assertIn("if (c[2] <= near_z || c[2] >= far_fade) return;", light)

    def test_every_instance_of_the_marker_name_is_drawn(self):
        """B1: vlight_glow walks the DCMD rows of the marker's name (case-insensitive) up to VLIGHT_INSTANCES, one glow row each."""
        body = function("vlight_glow")
        self.assertIn("if (marker < 0 || power <= 0.0f || v->type >= VEHICLE_TYPES_MAX || vehicle_model[v->type] < 0) return;", body)
        self.assertIn("const char *name = (const char *)(m->data + m->off[3] + (unsigned)marker * 68);", body)
        self.assertIn("for (unsigned i = 0; i < m->markers && drawn < VLIGHT_INSTANCES; i++) {", body)
        self.assertIn("if (strncasecmp((const char *)(m->data + m->off[3] + i * 68), name, 32)) continue;", body)
        self.assertIn("if (gain > 0.0f) vlight_glow_row(v, vp, (int)i, way, near_fade, far_fade, power * gain, rgb);", body)
        self.assertRegex(LEVEL, r"#define VLIGHT_INSTANCES 8\b")
        self.assertNotIn("first marker of that name", LEVEL)

    def test_headlights_share_the_flashlight_threshold_and_its_sensitivity(self):
        """One luminance switch (flashlight_update, 1.0: the AUTO FLASHLIGHT row went, #276 2026-11-11); the lights add no threshold of their own."""
        self.assertIn("flashlight_update(&flash,", LEVEL)
        self.assertNotIn("flash_sensitivity()", LEVEL)
        body = function("draw_vehicle_lights")
        self.assertNotIn("ON_BELOW", body)
        self.assertNotIn("OFF_ABOVE", body)
        self.assertNotIn("sensitivity", body)

    def test_glow_quad_is_shared_with_the_floor_glow(self):
        self.assertIn("glow_quad(quad, argb);", function("draw_floor_glow"))


class Strength(unittest.TestCase):
    def test_flare_strength_rule(self):
        src = function("vlight_strength") + r'''
#include <assert.h>
#include <math.h>
int main(void) {
    assert(fabsf(vlight_strength(3.0f, 3.0f, 6.0f) - 1.0f) < 1e-6f);   /* headlights: full inside 3 wu */
    assert(fabsf(vlight_strength(4.5f, 3.0f, 6.0f) - 0.5f) < 1e-6f);
    assert(vlight_strength(6.0f, 3.0f, 6.0f) == 0.0f);
    assert(vlight_strength(1.0f, 3.0f, 6.0f) == 1.0f);   /* closer than near: clamped */
    assert(fabsf(vlight_strength(27.0f, 4.0f, 50.0f) - 0.5f) < 1e-6f);   /* taillights: out to 50 wu */
    assert(vlight_strength(60.0f, 4.0f, 50.0f) == 0.0f);
    return 0;
}
'''
        with tempfile.TemporaryDirectory() as folder:
            c = Path(folder) / "t.c"
            c.write_text("#include <math.h>\n" + src.replace("static float", "float", 1), encoding="utf-8")
            exe = Path(folder) / "t.exe"
            subprocess.run([host_gcc(), "-std=gnu11", "-Wall", "-Werror", str(c), "-o", str(exe), "-lm"], check=True)
            subprocess.run([str(exe)], check=True)


class Instances(unittest.TestCase):
    """B1: vlight_glow (the real function text from src/level.c) over a fake DCMD marker table. vlight_glow_row is a stub that records the
    row index it is handed; the table has 11 rows, names at offset 0 of 68-byte rows, case-insensitive match, cap VLIGHT_INSTANCES."""

    def test_every_matching_row_up_to_the_cap(self):
        src = function("vlight_glow")
        cap = re.search(r"^#define VLIGHT_INSTANCES (\d+)", LEVEL, re.M).group(1)
        names = ["headlights", "taillights", "headlights", "HeadLights", "wheel", "headlights", "headlights",
                 "headlights", "headlights", "headlights", "headlights"]
        table = "".join(n.ljust(68, "\0") for n in names)
        c_table = ", ".join("0x%02x" % b for b in table.encode("latin-1"))
        program = r'''
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include <strings.h>
#include <stdio.h>
#define VEHICLE_TYPES_MAX 4
#define VLIGHT_INSTANCES %s
#define DCE_MULTIPLAYER 0
typedef struct { int type; } vehicle_t;
typedef struct { int unused; } vehicle_pose_t;
typedef struct { uint8_t *data; unsigned off[4]; unsigned markers; } model_t;
static uint8_t table_bytes[] = { %s };
static model_t model_table[1];
static model_t *models = model_table;
static int16_t vehicle_model[VEHICLE_TYPES_MAX] = { 0, -1, -1, -1 };
static int rows_called[32], calls;
static void vlight_glow_row(const vehicle_t *v, const vehicle_pose_t *vp, int row, float way, float near_fade, float far_fade, float power, const float rgb[3]) {
    (void)v; (void)vp; (void)way; (void)near_fade; (void)far_fade; (void)power; (void)rgb;
    rows_called[calls++] = row;
}
static float vlamp_view_gain(const vehicle_t *v, const vehicle_pose_t *vp, int row, float way) {
    (void)v; (void)vp; (void)row; (void)way;
    return 1.0f;   /* #177: the view gate is pinned in test_warthog_headlights.py; this harness runs the glow with view_gate 0 */
}
static int lh_live(void) { return 0; }   /* #217: the halo (test_eye_light.py); off here */
static uint32_t vlamp_marker_rows(const vehicle_t *v, int marker, float way) { (void)v; (void)marker; (void)way; return 0; }
static void lh_head_halo(const vehicle_t *v, const vehicle_pose_t *vp, int row, float power, float gain, const float rgb[3]) { (void)v; (void)vp; (void)row; (void)power; (void)gain; (void)rgb; }
%s
static void run(int marker, float power) {
    vehicle_t v = { 0 }; vehicle_pose_t vp = { 0 }; const float rgb[3] = { 1, 1, 1 };
    calls = 0;
    vlight_glow(&v, &vp, marker, 1.0f, 3.0f, 6.0f, power, rgb, 0);
}
int main(void) {
    model_table[0].data = table_bytes; model_table[0].off[3] = 0; model_table[0].markers = 11;
    run(0, 1.0f);   /* headlights: rows 0 2 3 (HeadLights) 5 6 7 8 9 10, capped at VLIGHT_INSTANCES */
    assert(calls == VLIGHT_INSTANCES);
    const int want[8] = { 0, 2, 3, 5, 6, 7, 8, 9 };
    for (int i = 0; i < 8; i++) assert(rows_called[i] == want[i]);
    run(1, 1.0f);   /* taillights: its one row */
    assert(calls == 1 && rows_called[0] == 1);
    run(4, 1.0f);   /* wheel: its one row */
    assert(calls == 1 && rows_called[0] == 4);
    run(0, 0.0f);   /* no power: nothing */
    assert(calls == 0);
    run(-1, 1.0f);  /* no marker: nothing */
    assert(calls == 0);
    run(11, 1.0f);  /* past the table: nothing */
    assert(calls == 0);
    vehicle_t gone = { 1 };
    vlight_glow(&gone, NULL, 0, 1.0f, 3.0f, 6.0f, 1.0f, NULL, 0);   /* no model for type 1 */
    assert(calls == 0);
    return 0;
}
''' % (cap, c_table, src)
        cc = host_gcc()
        with tempfile.TemporaryDirectory() as folder:
            c = Path(folder) / "instances.c"
            c.write_text(program, encoding="utf-8")
            exe = Path(folder) / "instances.exe"
            subprocess.run([cc, "-std=gnu11", "-Wall", "-Werror", "-Wno-unused-variable", str(c), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)


if __name__ == "__main__":
    unittest.main()


class WarthogHeadlightSpot(unittest.TestCase):
    """The ligh `vehicles\warthog\headlights light` (radius 12 wu, cone cos 0.5 -> 0, flags dynamic) as a frame light: OBJECT LIGHTING LIGHTS and up, campaign only, never a cutscene."""

    def test_wiring(self):
        text = (Path(__file__).resolve().parents[1] / "src" / "level.c").read_text(encoding="utf-8", errors="replace")
        i = text.index("static int vehicle_headlights_frame(dynlight_frame_light_t *out, int max) {")
        body = text[i:text.index("\n}\n", i)]
        self.assertIn("cinema_mode || !campaign_mode", body)
        self.assertIn('vlamp_rows(v->type, m, "headlights", 1.0f)', body)   # #177 option A: the front lamp pair (was the centre row "headlights_light")
        self.assertIn("l->radius = 12.0f;", body)
        self.assertIn("l->fscale = 1.0f / (0.5f - 0.0f);", body)   # the cone: 1 / (cos falloff - cos cutoff)
        self.assertIn("seat * vlamp_power[slot]", body)            # the same on / off rule as the glows
        self.assertIn("VHEAD_LIGHTS_MAX", text)
        j = text.index("static void dyn_frame_finish(void) {")
        self.assertIn("vehicle_headlights_frame(vh, VHEAD_LIGHTS_MAX)", text[j:j + 700])
