"""Enemy perception from the actor tags, stage 1 (FEATURE_GAPS F21, docs/archive/feature/PERCEPTION.md, src/perception.h): the vision rules against OpenCE actor_perception.c, sense() behind the runtime
flag (default OFF: the flat 18 wu, byte for byte), and the weapons.bin v14 perception row reader (a v13 file reads without rows). The weapons.bin v14 EXPORT (tools/assets/export_weapons.py,
parked until the bake window) is not part of this piece's tests."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))
GAMEPLAY = (ROOT / "src" / "gameplay.c").read_text(encoding="utf-8").replace("\r\n", "\n")
WEAPON_C = (ROOT / "src" / "weapon.c").read_text(encoding="utf-8")
WEAPON_H = (ROOT / "src" / "weapon.h").read_text(encoding="utf-8")


def build_and_run(test, sources, tmp, extra=()):
    exe = Path(tmp) / (test.replace(".c", "") + ".exe")
    build = subprocess.run([CC, "-std=gnu17", "-O2", "-ffast-math", "-Wall", "-Wextra", "-Werror", *extra, "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests" / test), *[str(ROOT / "src" / s) for s in sources], "-lm", "-o", str(exe)], capture_output=True, text=True)
    return build, exe


class Perception(unittest.TestCase):
    @unittest.skipUnless(CC, "host gcc missing")
    def test_the_lerps_stay_within_two_ulp_of_the_old_form(self):
        """shz_lerpf in perception_vision_distances: at most 2 ulp of the larger end point from (1 - t) a + t b over 49 k samples, inside the end points, exact at the span ends."""
        with tempfile.TemporaryDirectory() as tmp:
            build, exe = build_and_run("perception_lerp_test.c", [], tmp)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True, timeout=60)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)

    @unittest.skipUnless(CC, "host gcc missing")
    def test_the_vision_rules(self):
        with tempfile.TemporaryDirectory() as tmp:
            build, exe = build_and_run("perception_test.c", [], tmp)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("perception: ok", run.stdout)

    @unittest.skipUnless(CC, "host gcc missing")
    def test_sense_flag_off_is_the_flat_sensing_and_on_uses_the_rows(self):
        for hearing in (0, 1):   # 0 = a PERCEPTION_ON=0 build and the MP ELF (no stage 3 compiled in, a shot changes nothing), 1 = the campaign image (hearing)
            with tempfile.TemporaryDirectory() as tmp:
                build, exe = build_and_run("perception_sense_test.c", ["gameplay.c", "weapon.c", "collision.c"], tmp, ["-Dmemalign(a,n)=malloc(n)", "-DPERCEPTION_ON=%d" % hearing])
                self.assertEqual(build.returncode, 0, build.stderr)
                run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, "PERCEPTION_ON=%d: %s%s" % (hearing, run.stdout, run.stderr))
            self.assertIn("perception_sense: ok", run.stdout)

    def test_the_flag_is_off_by_default_and_the_flat_range_is_unchanged(self):
        self.assertIn("static int perception_on;   /* default off: sense() is the flat 18 wu */", GAMEPLAY)
        self.assertIn("const float reach = pp ? perception_max_distance(pp, knowledge) : 18.0f;", GAMEPLAY)
        self.assertIn("if (!pp || perception_accepts(&scan, a, -1, seen_at, d2)) { best = d2; target = -1; }", GAMEPLAY)
        self.assertIn("if (!pp || perception_accepts(&scan, a, i, seen_at, d2)) { best = d2; target = i; }", GAMEPLAY)
        self.assertIn("if (pp) perception_accrue(&scan);", GAMEPLAY)
        self.assertIn("if (!perception_on) return NULL;", GAMEPLAY)
        self.assertEqual(GAMEPLAY.count("perception_on"), 3)   # the flag, its setter, the row gate: nothing else reads it

    def test_the_reader_accepts_v13_without_rows_and_v14_with(self):
        self.assertIn("#define WEAPONS_BIN_V13 13", WEAPON_C)
        self.assertIn("#define WEAPONS_BIN_V14 14", WEAPON_C)
        self.assertIn("#define WEAPONS_BIN_V15 15", WEAPON_C)   # still read (F-DECAL-SIZES v16: the decal size bytes)
        self.assertIn("#define WEAPONS_BIN_VERSION 17", WEAPON_C)   # v17: #172 tracer byte
        self.assertIn("h.version != WEAPONS_BIN_V13 && h.version != WEAPONS_BIN_V14 && h.version != WEAPONS_BIN_V15 && h.version != WEAPONS_BIN_V16 && h.version != WEAPONS_BIN_VERSION", WEAPON_C)
        self.assertIn('_Static_assert(sizeof(header_t) == 164, "weapons.bin header");', WEAPON_C)
        self.assertIn('_Static_assert(offsetof(header_t, percep_off) == 156, "weapons.bin v11 to v13 header is the first 156 bytes");', WEAPON_C)
        self.assertIn("const int percep = h.version >= WEAPONS_BIN_V14;", WEAPON_C)
        self.assertIn("const uint32_t ai_stride = h.version >= WEAPONS_BIN_V13 ?", WEAPON_C)   # the AI record is the v13 one in v14 too
        self.assertIn("table.percep_count = percep ? h.variant_count : 0;", WEAPON_C)
        self.assertIn("return table.loaded && i < table.percep_count && table.percep[i].max_vision > 0.0f ? &table.percep[i] : NULL;", WEAPON_C)
        self.assertIn("} wpn_percep_t;", WEAPON_H)


if __name__ == "__main__":
    unittest.main()
