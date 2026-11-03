"""DYNAMIC DRAW DISTANCE controller (src/dyndist.h), host tested in C (tests/dyndist_test.c). Run: python -m unittest tests.test_dyndist"""
import json
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def body(sig):
    start = LEVEL.index(sig)
    return LEVEL[start:LEVEL.index("\n}\n", start)]


class Numbers(unittest.TestCase):
    def test_c_header(self):
        cc = shutil.which("gcc")
        if not cc:
            self.skipTest("no gcc")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "dyndist_test.exe"
            build = subprocess.run([cc, "-std=gnu17", "-O1", "-Wall", "-Wextra", "-Werror", "-DDYN_S3_ENABLE=1", "-I" + str(ROOT / "src"), str(ROOT / "tests/dyndist_test.c"), "-lm", "-o", str(exe)],
                                   capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("dyndist_test: ok", run.stdout)


class OneBudget(unittest.TestCase):
    """Her requests B/C/D (2026-10-29): one controller (dyndist.h) drives FRAME FAR (S1), the draw distance (S2) and the detail distance (S3), with a
    vehicle floor and a fixed 90% underground. Source pins for the level wiring; the numbers are in tests/dyndist_test.c."""

    def test_s1_active_accessor(self):
        h = (ROOT / "src" / "dyndist.h").read_text(encoding="utf-8")
        self.assertIn("dyndist_s1_active(const dyndist_t *d) { return d->s1_on && d->s1_shed; }", h)
        self.assertIn("dyndist_s1_shed(dyndist_t *d, int shed)", h)
        self.assertIn("first thing S1 sheds", h)   # the drop-order note in the header

    def test_header_numbers(self):
        h = (ROOT / "src" / "dyndist.h").read_text(encoding="utf-8")
        num = lambda name: float(re.search(r"#define %s ([0-9.]+)f?" % name, h).group(1))
        self.assertEqual(num("DYN_FLOOR_PCT"), 30.0)
        self.assertEqual(num("DYN_VEHICLE_FLOOR_PCT"), 50.0)
        self.assertEqual(num("DYN_PIN_PCT"), 90.0)
        self.assertEqual(num("DYN_DETAIL_MIN_IDX"), 2)   # 6 wu (18 m), never OFF
        self.assertEqual(num("DYN_DETAIL_WU_S"), 4.0)    # 1 wu per 0.25 s
        self.assertEqual(num("DYN_S3_ENABLE"), 0)        # F-DYNAMIC-RECOVERY: S3 off until measured
        self.assertEqual(num("DYN_FAST_MS"), 31.0)

    def test_dd_frame_wiring(self):
        frame = body("static void dd_frame(void) {")
        self.assertIn("dyndist_stages(&dd_ctl, frame_far_on, frame_far_sat, player_vehicle >= 0, ug_frame());", frame)
        self.assertLess(frame.index("dyndist_stages("), frame.index("dyndist_update("))
        self.assertIn("if (dd_ctl.detail_on) detail_far = dd_ctl.detail;", frame)
        self.assertIn("underground=%d sky=%d", frame)   # the VERBOSE row: latch and the camera cluster's sky
        apply = body("static void video_apply_options(const video_t *video) {")
        self.assertIn("dyndist_detail(&dd_ctl, video_detail_distance,", apply)
        self.assertLess(apply.index("dyndist_reset(&dd_ctl)"), apply.index("dyndist_detail(&dd_ctl"))
        # no new menu value, no settings byte: S3 rides on DRAW DISTANCE DYNAMIC
        self.assertIn("dd_on = video_draw_dynamic(scenery_option) && !firefight_mode;", apply)
        # v43: the mode after the ceiling (it caps the top at 90 %), STRONG = the v39-42 DYNAMIC
        self.assertLess(apply.index("dyndist_set_ceiling(&dd_ctl, dd_map_ceiling());"), apply.index("dyndist_mode(&dd_ctl, dd_strong);"))
        self.assertIn("const int dd_strong = scenery_option == VIDEO_DRAW_DYNAMIC_STRONG;", apply)

    def test_underground_latch(self):
        frame = body("static int ug_frame(void) {")
        self.assertIn("campaign_contains(&campaign.volumes[ug_exit[i]], cam)", frame)
        self.assertIn("campaign_contains(&campaign.volumes[ug_enter[i]], cam)", frame)
        self.assertIn("if (campaign.state.bsp != ug_bsp) { ug_bsp = campaign.state.bsp; ug_latched = 0; }", frame)
        self.assertIn("ug_latched = 0;", body("static int restore_checkpoint(void) {"))

    def test_ug_bind_bounded(self):
        """ug_bind fills ug_enter / ug_exit only up to their size: a package whose volumes repeat a table name never writes past them. The real ug_rows /
        ug_bind text from level.c, compiled with stub campaign and map data (every a30 name present 20 times); canaries right after each array."""
        cc = shutil.which("gcc")
        if not cc:
            self.skipTest("no gcc")
        code = LEVEL[LEVEL.index("#define UG_ENTER_MAX"):LEVEL.index("\n}\n", LEVEL.index("static void ug_bind(void) {")) + 3]
        self.assertIn("ug_enter_n < UG_ENTER_MAX", code)
        self.assertIn("ug_exit_n < UG_EXIT_MAX", code)
        decl = re.search(r"static uint16_t ug_enter\[UG_ENTER_MAX\], ug_exit\[UG_EXIT_MAX\];[^\n]*\n", code)
        self.assertIsNotNone(decl)
        code = code.replace(decl.group(0), "static struct { uint16_t enter[UG_ENTER_MAX], canary_a[64], exit[UG_EXIT_MAX], canary_b[64]; } ug_mem;\n"
                                          "#define ug_enter ug_mem.enter\n#define ug_exit ug_mem.exit\n")
        rows = code[code.index("ug_rows[] = {"):code.index("};", code.index("ug_rows[] = {"))]
        names = ", ".join('"%s"' % n for n in re.findall(r'"([^"]+)"', rows)[1:])
        harness = r"""#include <stdio.h>
#include <stdint.h>
#include <string.h>
typedef struct { char name[32]; float origin[3], basis[9], extent[3]; } campaign_volume_t;
typedef struct { const char *id; } map_info_t;
static struct { campaign_volume_t *volumes; uint32_t volume_count; } campaign;
static const map_info_t a30_info = { "a30" };
static unsigned map_current(void) { return 0; }
static const map_info_t *map_info(unsigned m) { (void)m; return &a30_info; }
""" + code + r"""
static const char *names[] = { NAMES };
#define NN (sizeof(names) / sizeof(names[0]))
int main(void) {
    static campaign_volume_t vols[20 * NN];
    unsigned n = 0;
    for (unsigned rep = 0; rep < 20; rep++) for (unsigned k = 0; k < NN; k++) strncpy(vols[n++].name, names[k], 31);
    campaign.volumes = vols; campaign.volume_count = n;
    memset(&ug_mem, 0x5a, sizeof(ug_mem));
    ug_bind();
    for (unsigned i = 0; i < 64; i++) if (ug_mem.canary_a[i] != 0x5a5a || ug_mem.canary_b[i] != 0x5a5a) { printf("overflow\n"); return 1; }
    (void)ug_volumes; (void)ug_latched; (void)ug_bsp;
    printf("enter %u exit %u\n", ug_enter_n, ug_exit_n);
    return !(ug_enter_n == UG_ENTER_MAX && ug_exit_n == UG_EXIT_MAX);
}
""".replace("NAMES", names)
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "ug_bind_test.c"
            src.write_text(harness, encoding="utf-8")
            exe = Path(tmp) / "ug_bind_test.exe"
            build = subprocess.run([cc, "-std=gnu17", "-O1", "-Wall", "-Wextra", "-Werror", str(src), "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr + harness)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("enter 7 exit 6", run.stdout)

    def test_a30_rows_match_the_data(self):
        """The a30 ENTER volumes lie wholly under the cave roof (no sample point in a sky cluster); the EXIT volumes are the open mouths: every sample point in a
        sky cluster except 4 of cave_entrance_fat's (its edge reaches under the roof), as level.c ug_rows and docs/archive/graphics/CULLING.md say (built a30 data, 216 points a
        volume, each tested in a30_a and a30_b)."""
        inv_path = ROOT / "assets_build" / "a30" / "campaign" / "inventory.json"
        bsp_root = ROOT / "assets_build" / "a30" / "bsp"
        if not inv_path.exists() or not (bsp_root / "a30_a.dcb").exists():
            self.skipTest("a30 not built")
        row = re.search(r'\{ "a30", \{ ([^}]*) \},\s*\{ ([^}]*) \} \}', LEVEL)
        self.assertIsNotNone(row)
        names = lambda text: [n for n in re.findall(r'"([^"]+)"', text)]
        enter, exit_ = names(row.group(1)), names(row.group(2))
        import sys
        sys.path.insert(0, str(ROOT / "tests"))
        import bsp_replay as R
        bsps = [R.load(str(bsp_root) + "/", n) for n in ("a30_a", "a30_b")]
        vols = {v["name"]: v for v in json.loads(inv_path.read_text())["trigger volumes"]}

        def census(v):
            f, u = v["rotation vector forward"], v["rotation vector up"]
            l = (u[1] * f[2] - u[2] * f[1], u[2] * f[0] - u[0] * f[2], u[0] * f[1] - u[1] * f[0])
            o, e = v["starting corner"], v["ending corner offset"]
            sky = nosky = 0
            n = 6   # 216 points, as level.c's evidence
            for i in range(n):
                for j in range(n):
                    for k in range(n):
                        a, b, c = (i + .5) / n * e[0], (j + .5) / n * e[1], (k + .5) / n * e[2]
                        p = [o[t] + f[t] * a + l[t] * b + u[t] * c for t in range(3)]
                        for B in bsps:
                            cl = R.cluster_at(B, p)
                            if cl >= 0:
                                if B.clusters[cl][4] >= 0: sky += 1
                                else: nosky += 1
            return sky, nosky

        for name in enter:
            sky, nosky = census(vols[name])
            self.assertEqual(sky, 0, name)
            self.assertGreater(nosky, 0, name)
        self.assertEqual(sorted(exit_), sorted(["cave_entrance", "cave_entrance_fat", "bsp0,1", "cave_exit", "cave_exit_fat"]))
        for name in exit_:
            sky, nosky = census(vols[name])
            self.assertGreater(sky, 0, name)
            if name == "cave_entrance_fat":   # the one exception the docs name: 4 points under the roof, against 73 in the sky
                self.assertLessEqual(nosky, 4, name)
                self.assertGreater(sky, 10 * nosky, name)
            else:   # the open mouths: no point under the roof
                self.assertEqual(nosky, 0, name)

class CeilingWiring(unittest.TestCase):
    LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")

    def test_the_per_map_table_is_pinned(self):
        t = self.LEVEL[self.LEVEL.index("dd_ceiling_table[] = {"):]
        t = t[:t.index("};")]
        rows = dict(re.findall(r'\{ "(\w+)", (\d+) \}', t))
        self.assertEqual(rows, {"a30": "95", "c10": "50", "c40": "50", "d40": "65"})   # every other map 100 %: a50, b30, b40, d20 are under the budget with the portals counted
        self.assertTrue(all(int(v) >= 50 for v in rows.values()))

    def test_ceiling_applies_only_while_dynamic_drives_in_the_campaign(self):
        fn = self.LEVEL[self.LEVEL.index("static float dd_map_ceiling(void) {"):]
        fn = fn[:fn.index(chr(10) + "}" + chr(10))]
        self.assertIn("if (!campaign_mode || firefight_mode) return 100.0f;", fn)
        self.assertIn("dyndist_set_ceiling(&dd_ctl, dd_map_ceiling());", self.LEVEL)   # inside `if (dd_on)`: a fixed slider is untouched
        self.assertIn("VIDEO_DRAW_INDEX((int)dd_start_pct())", self.LEVEL)
        self.assertIn("ceil %.0f%% s1 %s", self.LEVEL)                                 # the VERBOSE DYN row


if __name__ == "__main__":
    unittest.main()
