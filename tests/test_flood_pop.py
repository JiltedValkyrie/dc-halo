"""#153 the Flood's death pop, option C (src/flood_pop.c: analytic bits, one cloud per death sized from the body, the carrier's flare and skins,
the death fx's own fill budget). tests/flood_pop_test.c is the host test (counts, lifetimes, closed-form motion against a numeric integration, the
fill allotment, slot recycling, the gun-kill cloud); this file builds and runs it and pins the wiring in src/level.c and the tracker row."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")
HEADER = (ROOT / "src" / "flood_pop.h").read_text(encoding="utf-8")
FLOOD_C = (ROOT / "src" / "flood_pop.c").read_text(encoding="utf-8")


def _gcc():
    for cand in (shutil.which("gcc"), "/c/msys64/mingw64/bin/gcc.exe", "/usr/bin/gcc"):
        if cand and os.path.exists(cand):
            return cand
    return None


class FloodPopHost(unittest.TestCase):
    def test_host_test_passes(self):
        gcc = _gcc()
        if gcc is None:
            self.skipTest("no host gcc")
        with tempfile.TemporaryDirectory(prefix="fp153_", dir=os.environ.get("TEMP")) as tmp:
            exe = Path(tmp) / "flood_pop_test.exe"
            cmd = [gcc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I" + str(ROOT / "src"), "-I" + str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                   "-Dmemalign(a,n)=malloc(n)", str(ROOT / "tests/flood_pop_test.c"), str(ROOT / "src/flood_pop.c"), "-lm", "-o", str(exe)]
            r = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            out = subprocess.run([str(exe)], cwd=ROOT, capture_output=True, text=True)
            self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
            self.assertIn("flood_pop_test: OK", out.stdout)


class FloodPopPins(unittest.TestCase):
    def test_constants(self):
        for line in ("#define FP_SLOTS 8", "#define FP_CARRIER_LIVE 1", "#define FP_FILL_SCREEN_FRACTION 0.25f", "#define FP_CARRIER_CLOUDS 1",
                     "#define FP_SIZE_INFECTION 1.3f", "#define FP_SIZE_COMBAT 1.3f", "#define FP_SIZE_CARRIER 1.2f", "#define FP_INF_HOLD 0.2f",
                     "#define FP_INF_FADE 0.3f", "#define FP_CARRIER_HOLD 2.0f", "#define FP_BODY_R_INFECTION 0.20f", "#define FP_BODY_R_CARRIER 0.70f"):
            self.assertIn(line, HEADER)

    def test_level_wiring(self):
        self.assertIn('#include "flood_pop.h"', LEVEL)
        self.assertIn("flp_start(kind,(unsigned)matfx_tier(),at,flp_hash(++flood_pop_serial,key),body_r);", LEVEL)
        self.assertIn("flood_pop_at(FP_KIND_CARRIER,pos,FP_BODY_R_CARRIER,flood_snd[1])", LEVEL)
        self.assertIn("flood_pop_at(FP_KIND_INFECTION,centre,FP_BODY_R_INFECTION,flood_snd[0])", LEVEL)
        self.assertIn("flood_pop_at(FP_KIND_GUN,centre,FP_BODY_R_COMBAT,WPN_NONE)", LEVEL)
        self.assertIn("flp_update(dt);", LEVEL)
        self.assertIn("PROFILE_JOB(FP_FX, FX_TIMED(1, draw_flood_pop()));", LEVEL)
        self.assertIn("flp_cloud_allot(base, cloud_px, nc, cap, scale);", LEVEL)
        # pass 1 gives every cloud an index (a culled one pushes area 0); pass 2 consumes one index per cloud
        self.assertIn("if (it.cloud) { if (nc < FP_SLOTS) cloud_px[nc++] = area; }", LEVEL)
        self.assertIn("const int cull = vz - r < near_z || vz > FAR_Z;", LEVEL)
        self.assertNotIn("if (vz - r < near_z || vz > FAR_Z) continue;\n            const float side", LEVEL)
        self.assertIn("const float cap = FP_FILL_SCREEN_FRACTION * fill_w * fill_h;", LEVEL)
        self.assertNotIn("flood_fx_at(", LEVEL)   # the matfx flood rows are no longer started by the pops
        self.assertNotIn("MATFX_FLOOD_INFECTION,centre", LEVEL)
        # Lead 2026-11-09: the pop is for the death only; a blast HURT pops nothing; a blast-killed carrier gets the carrier pop
        self.assertIn("const int blast=kind==GP_EVENT_ACTOR_DEAD && a->death_kind==GP_HIT_EXPLOSION;", LEVEL)
        self.assertIn("if(blast && a->kind==GP_FLOODCOMBAT) flood_pop_at(FP_KIND_COMBAT,", LEVEL)
        # v4 (Parity 2026-11-08): one pop per carrier death: a blast-killed carrier pops at its CARRIER_BURST only, never at the death
        self.assertNotIn("a->kind==GP_CARRIER ? FP_KIND_CARRIER", LEVEL)
        self.assertIn("flood_pop_at(FP_KIND_CARRIER,pos,FP_BODY_R_CARRIER,flood_snd[1])", LEVEL)
        # v4: no flood pops in MP: the pop code is campaign-only, MP gets the stub
        self.assertIn("#if DCE_MULTIPLAYER\nstatic void flood_pop_at(", LEVEL)
        self.assertIn("#if !DCE_MULTIPLAYER   /* #153: no flood pops in MP", LEVEL)
        self.assertIn("#if !DCE_MULTIPLAYER   /* #153: the MP image carries no flood pops", FLOOD_C)
        self.assertNotIn("((int)target[2]&2)", LEVEL)
        self.assertNotIn("flood_pop_at(FP_KIND_COMBAT,centre,a->kind==GP_CARRIER", LEVEL)

    def test_flesh_bits_are_the_vent_sheet_with_its_key_colour_as_alpha(self):
        # #196, her word 2026-11-14: the flesh bits stay on the vent sheet (FX_SHEET_VENT); the black round its dots is alpha 0 in the bake, not a different sheet
        self.assertEqual(FLOOD_C.count("out->sheet = FX_SHEET_VENT;"), 3)   # carrier bits, gun bits, infection / combat bits
        self.assertIn("    out->sheet = FX_SHEET_SMOKE;\n    if (idx == 0) {", FLOOD_C)   # the cloud and the skins stay on the smoke sheet

    def test_the_bake_reads_the_black_key_as_a_ramped_alpha(self):
        import sys
        import numpy as np
        from PIL import Image
        sys.path.insert(0, str(ROOT / "tools" / "assets"))
        import convert_bitmaps as cbm
        path = chr(92).join(("effects", "particles", "energy", "bitmaps", "smoke white c generic"))
        self.assertIn(path, cbm.KEY_TO_ALPHA)
        arr = np.zeros((1, 6, 4), np.uint8)
        arr[..., 3] = 255                                   # the source: opaque black round the dots
        for x, level in enumerate((0, cbm.KEY_TO_ALPHA_MAX, cbm.KEY_TO_ALPHA_MAX + cbm.KEY_TO_ALPHA_SPAN // 2, cbm.KEY_TO_ALPHA_MAX + cbm.KEY_TO_ALPHA_SPAN, 200, 255)):
            arr[0, x, :3] = (level, level // 2, 0)         # the brightest channel is the red one
        out = np.asarray(cbm.key_black_to_alpha(Image.fromarray(arr, "RGBA")))[0]
        self.assertEqual([int(v) for v in out[:, 3]], [0, 0, 128, 255, 255, 255])   # key clear, half way half, the span's end and above opaque
        self.assertEqual(tuple(out[4, :3]), (200, 100, 0))   # the colour is kept
        half = arr.copy()
        half[0, 5, 3] = 100                                  # a source alpha is scaled, not replaced
        self.assertEqual(int(np.asarray(cbm.key_black_to_alpha(Image.fromarray(half, "RGBA")))[0, 5, 3]), 100)
        src = (ROOT / "tools" / "assets" / "convert_bitmaps.py").read_text(encoding="utf-8")
        self.assertIn("if tag.path.lower() in KEY_TO_ALPHA and fmt == FMT_1555:\n            fmt = FMT_4444", src.replace("\r\n", "\n"))

    def test_tracker_row(self):
        gaps = (ROOT / "docs" / "plans" / "FEATURE_GAPS.md").read_text(encoding="utf-8")
        self.assertIn("| F-FLOOD-POP-C |", gaps)


if __name__ == "__main__":
    unittest.main()
