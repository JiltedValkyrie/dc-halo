"""F-RAM-DEV-OVERLAYS (her 2026-11-27): the dev screens are compiled only into a PARITYTEST / dev image; a release image drops them. Pinned in source."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8")


class DevOverlays(unittest.TestCase):
    def test_flag_follows_the_image_name(self):
        make = read("Makefile")
        self.assertIn("DEV_OVERLAYS ?= $(SERIAL_VERBOSE)", make)            # PARITYTEST in CDI_OUT = 1, every other image 0
        self.assertIn("build/level.o: EXTRA_CFLAGS += -DDEV_OVERLAYS=$(DEV_OVERLAYS)", make)
        self.assertIn('@echo "$(SERIAL_VERBOSE) $(PVR_FX) $(DEV_OVERLAYS) $(SERIAL_BOOT)" > $@.tmp', make)   # the stamp rebuilds level.o when it changes
        mp = read("mk/mp.mk")
        self.assertIn("MP_DEV_OVERLAYS ?= $(MP_SERIAL_VERBOSE)", mp)
        self.assertIn("build/mp/level.o: EXTRA_CFLAGS += -DDEV_OVERLAYS=$(MP_DEV_OVERLAYS)", mp)
        header = read("src/dev_overlays.h")
        self.assertIn("#define DEV_OVERLAYS SERIAL_VERBOSE", header)

    def test_the_dev_screens_sit_behind_the_flag(self):
        s = read("src/level.c")
        self.assertIn('#include "dev_overlays.h"', s)
        self.assertIn("if (DEV_OVERLAYS && show_stats)\n        PROFILE_JOB_ALWAYS(FP_OVERLAY, draw_stats());", s)   # draw_stats, verbose_build and the panel views
        self.assertIn('if (DEV_OVERLAYS) camdiag_print("start", frame_us);', s)
        self.assertIn('if (DEV_OVERLAYS) camdiag_print("SLOW", frame_us);', s)
        self.assertIn('DEV_OVERLAYS && (CAMDIAG || show_stats >= 2) && ++every >= 120', s)
        self.assertIn("if (!DEV_OVERLAYS || og_state != 1 || !og_panel) return;", s)   # og_panel_draw
        self.assertIn("if (!DEV_OVERLAYS || (!serial_verbose && !og_panel)) return;", s)   # the panel's toggle

    def test_player_screens_stay_out_of_the_flag(self):
        s = read("src/level.c")
        i = s.index("static void profile_overlay_draw(void) {")
        self.assertNotIn("DEV_OVERLAYS", s[i:i + 6000])                      # the achievement toast and the SAVING corner
        self.assertNotIn("DEV_OVERLAYS", read("src/menu_draw.c"))           # the OUTPOST PROFILE page


if __name__ == "__main__":
    unittest.main()
