"""FOGGY HILL soft limbs: the pack cache and vertex runs of src/head_ss_cache.h (level.c head_ss_node_pack / head_ss_part_vertices) driven on the host by
tests/head_ss_cache_test.c against the every-column shade, at the game's SH4DOW_COLUMN_MAX 16 and with eviction forced (1 and 3 slots)."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LIB = ROOT / "third_party" / "SH4DER-PVR"
SHZ = ROOT / "third_party" / "SH4DER-PVR" / "third_party" / "sh4zam"


def run(defines=(), paks=()):
    cc = shutil.which(os.environ.get("CC", "gcc"))
    if not cc:
        raise unittest.SkipTest("host gcc unavailable")
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "hsc.exe"
        subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-DSH4DOW_COLUMN_MAX=16", *defines, "-I", str(ROOT / "src"), "-I", str(SHZ / "include"),
                        "-I", str(LIB / "include"), str(ROOT / "tests" / "head_ss_cache_test.c"), str(LIB / "src" / "sh4dow_dc.c"),
                        str(SHZ / "source" / "sw" / "shz_xmtrx_sw.c"), "-lm", "-o", str(exe)], check=True)
        p = subprocess.run([str(exe), *[str(x) for x in paks]], capture_output=True, text=True)
    return p.returncode, p.stdout


class CacheTests(unittest.TestCase):
    def check(self, defines=(), paks=()):
        code, out = run(defines, paks)
        self.assertEqual(code, 0, out)
        self.assertRegex(out, r"SYNTHETIC verts 3000 .* mismatches 0 .* cache errors 0", out)
        self.assertRegex(out, r"TOTAL verts \d+ mismatches 0 .* cache errors 0", out)
        return out

    def test_synthetic(self):
        """More keys than slots, runs past HEAD_SS_RUN, blends, out of range node ids: every vertex equals the every-column shade."""
        out = self.check()
        self.assertIn("HEAD_SS_PACKS 32 SH4DOW_COLUMN_MAX 16 pack 528 B", out)

    def test_eviction_forced(self):
        """One slot (every lookup of another key evicts) and three: the same darkness, more builds."""
        for slots in (1, 3):
            out = self.check(defines=[f"-DHEAD_SS_PACKS={slots}"])
            builds = int(re.search(r"SYNTHETIC .* builds (\d+)", out).group(1))
            self.assertGreater(builds, 148, out)

    def test_shipped_models(self):
        """Every skinned model of the built paks, two lights, every part and what draw_regions draws per OBJECT DETAIL tier and far: 0 mismatches at 32
        slots and with eviction forced. Skipped without a built pak."""
        paks = sorted((ROOT / "assets_build" / "disc").glob("*/models.pak"))
        if not paks:
            raise unittest.SkipTest("no built models.pak")
        out = self.check(paks=paks)
        self.assertRegex(out, r"FRAMES TIER 3 \(Xtreme\) +\d+ character-frames", out)
        self.check(defines=["-DHEAD_SS_PACKS=1"], paks=paks)


class WiringTests(unittest.TestCase):
    def test_game_uses_the_header_and_16_columns(self):
        level = (ROOT / "src" / "level.c").read_text(encoding="utf-8")
        make = (ROOT / "Makefile").read_text(encoding="utf-8")
        header = (LIB / "include" / "sh4dow_dc.h").read_text(encoding="utf-8")
        self.assertIn('#include "head_ss_cache.h"', level)
        for call in ("head_ss_cache_find(", "head_ss_cache_take(", "head_ss_cache_reset(", "head_ss_run_end(", "head_ss_blended("):
            self.assertIn(call, level)
        self.assertNotIn("head_ss_nodes.key[", level)   # no linear scan of the slots
        self.assertIn("_Static_assert(HEAD_SS_MAX <= SH4DOW_COLUMN_MAX", level)
        self.assertRegex(make, r"\nSH4DOW_COLUMNS = 16\n")
        self.assertIn("-DSH4DOW_COLUMN_MAX=$(SH4DOW_COLUMNS)", make)
        self.assertIn("build/level.o build/sh4dow_dc.o: $(COLUMNS_STAMP)", make)   # both rebuild when the value changes
        # the library's one difference from upstream bed4aa3: the default stays 32, a client may define its own
        self.assertRegex(header, r"#ifndef SH4DOW_COLUMN_MAX\n#define SH4DOW_COLUMN_MAX 32 [^\n]*\n#endif")


if __name__ == "__main__":
    unittest.main()
