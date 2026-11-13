"""MODEL_SUPPORT_O3 (Makefile, tracker F-MODEL-SUPPORT-O3): the A/B switch that builds the model path's support objects (anim fx objlight dynlight matfx) at -O3. Source rules only
(make does not run here): default 1, MODEL_SUPPORT_O3=0 is the escape, -O3 only inside `ifeq ($(MODEL_SUPPORT_O3),1)`, the list is the five objects, none of them cold or in another -O3
list, the stamp rebuilds them, and mk/mp.mk mirrors the same list. level.c and level_opt.h are not part of it."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MAKEFILE = (ROOT / "Makefile").read_text(encoding="utf-8")
MP = (ROOT / "mk/mp.mk").read_text(encoding="utf-8")
OBJS = "build/anim.o build/fx.o build/objlight.o build/dynlight.o build/matfx.o"
SWITCHES = r"ifeq \(\$\((?:MODEL_SUPPORT_O3|COLLISION_O3)\),1\)\n.*?\nendif\n|^#[^\n]*"


class ModelSupportO3(unittest.TestCase):
    def test_default_on_with_zero_as_the_escape(self):
        self.assertIn("\nMODEL_SUPPORT_O3 ?= 1\n", MAKEFILE)   # ?= : a make argument or environment value (=0) still wins
        self.assertNotIn("MODEL_SUPPORT_O3 ?= 0", MAKEFILE)
        self.assertIn("MODEL_SUPPORT_O3=0 is the A/B escape", MAKEFILE)

    def test_o3_only_inside_the_switch(self):
        for text, objs in ((MAKEFILE, "$(MODEL_SUPPORT_O3_OBJS)"), (MP, "$(MP_MODEL_SUPPORT_O3_OBJS)")):
            self.assertIn(f"ifeq ($(MODEL_SUPPORT_O3),1)\n{objs}: EXTRA_CFLAGS += -O3\nendif\n", text)
            outside = re.sub(SWITCHES, "", text, flags=re.S | re.M)
            self.assertNotIn("-O3", outside)   # nothing else gained an -O3 (the COLLISION_O3 block is the one other switch)

    def test_the_five_objects_and_their_stamp(self):
        self.assertIn(f"MODEL_SUPPORT_O3_OBJS = {OBJS}\n", MAKEFILE)
        self.assertIn("$(MODEL_SUPPORT_O3_OBJS): $(MODEL_SUPPORT_O3_STAMP)\n", MAKEFILE)
        self.assertIn('@echo "$(MODEL_SUPPORT_O3)" > $@.tmp', MAKEFILE)
        self.assertIn("MP_MODEL_SUPPORT_O3_OBJS = $(patsubst build/%,build/mp/%,$(MODEL_SUPPORT_O3_OBJS))\n", MP)
        self.assertIn("$(MP_MODEL_SUPPORT_O3_OBJS): $(MODEL_SUPPORT_O3_STAMP)\n", MP)
        cold = " ".join(re.findall(r"^COLD_OBJS \+?= (.*)$", MAKEFILE, re.M))
        collision = re.search(r"^COLLISION_O3_OBJS = (.*)$", MAKEFILE, re.M).group(1)
        for obj in OBJS.split():
            self.assertNotIn(obj, cold)        # -Os on a cold object would fight the -O3
            self.assertNotIn(obj, collision)   # one switch per object
            self.assertTrue((ROOT / "src" / (obj[len("build/"):-2] + ".c")).is_file(), obj)

    def test_level_c_is_not_part_of_it(self):
        self.assertNotIn("build/level.o", re.search(r"^MODEL_SUPPORT_O3_OBJS = (.*)$", MAKEFILE, re.M).group(1))


if __name__ == "__main__":
    unittest.main()
