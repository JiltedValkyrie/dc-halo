"""#121 (Lead 2026-11-08, F-DEBUG-START-POINTS): a PARITYTEST image (SERIAL_VERBOSE 1) adds the a10 START POINT HATCH (a10f, in front of the Jeffrey tube hatch, facing it)
after FINAL; a release / tester image (SERIAL_VERBOSE 0) keeps the six rows. Host compiled at both values."""
import math
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

HARNESS = r'''
#include <stdio.h>
#include "campaign.h"
unsigned map_start_count(unsigned map);
int main(void) {
    printf("%u %u %s %s\n", campaign_section_count(0), map_start_count(0), campaign_section_name(5), campaign_section_name(6));
    return 0;
}
'''


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8")


class HatchStart(unittest.TestCase):
    def test_source(self):
        c = read("src/campaign.c")
        self.assertIn("#define SECTION_ROWS (CAMPAIGN_SECTIONS + SERIAL_VERBOSE)", c)
        self.assertIn('    { "HATCH", NULL, NULL, 2 },   /* hatch_point below */', c)
        self.assertIn('static const campaign_point_t hatch_point = { "__section_hatch", { -54.79f, -17.01f, 2.04f }, -1.5707964f, 0.0f, 5u };', c)
        self.assertIn("if (!sections[section].flag) p = &hatch_point;", c)
        self.assertIn("(SERIAL_VERBOSE && !sections[section].volume) ||", c)   # HATCH has no volume to settle in
        self.assertIn("#define A10_SECTIONS (6 + SERIAL_VERBOSE)", read("src/map.c"))
        mk = read("Makefile")
        self.assertIn("build/loading.o build/campaign.o build/map.o build/hud.o build/menu_sink_hud.o: EXTRA_CFLAGS += -DSERIAL_VERBOSE=$(SERIAL_VERBOSE)", mk)
        self.assertIn("build/loading.o build/campaign.o build/map.o build/hud.o build/menu_sink_hud.o: $(SERIAL_STAMP)", mk)

    def test_point_faces_the_hatch(self):
        door = (-54.79, -19.51)   # bsp5_door (assets_build/a10/placements.json machine:223)
        at, yaw = (-54.79, -17.01), -1.5707964
        self.assertAlmostEqual(math.dist(at, door), 2.5, places=2)
        to = math.atan2(door[1] - at[1], door[0] - at[0])
        self.assertAlmostEqual(to, yaw, places=4)

    def test_rows_by_image(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "h.c"
            src.write_text(HARNESS, encoding="utf-8")
            for verbose, rows, last in ((0, 6, "?"), (1, 7, "HATCH")):
                exe = Path(tmp) / f"h{verbose}.exe"
                subprocess.run([cc, "-std=gnu17", "-O2", f"-DSERIAL_VERBOSE={verbose}", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                                "-Dmemalign(a,n)=malloc(n)", str(src), str(ROOT / "src/campaign.c"), str(ROOT / "src/map.c"), "-lm", "-o", str(exe)],
                               check=True, capture_output=True, text=True)
                out = subprocess.run([str(exe)], check=True, capture_output=True, text=True).stdout.split()
                self.assertEqual(out, [str(rows), str(rows), "FINAL", last], verbose)


if __name__ == "__main__":
    unittest.main()
