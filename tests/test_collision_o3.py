"""COLLISION_O3 (Makefile, tracker F-COLLISION-O3): the A/B switch that builds the walk and trace objects at -O3. Source rules only (make does not run here):
the default is 1 (her yes 2026-11-10), COLLISION_O3=0 is the A/B escape, -O3 is added only inside `ifeq ($(COLLISION_O3),1)`, the list is the five collision objects, the stamp rebuilds them, and mk/mp.mk mirrors the same list."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MAKEFILE = (ROOT / "Makefile").read_text(encoding="utf-8")
MP = (ROOT / "mk/mp.mk").read_text(encoding="utf-8")
OBJS = "build/bipmove.o build/collision.o build/objcoll.o build/actor_mover.o build/devices.o"


class CollisionO3(unittest.TestCase):
    def test_default_on_with_zero_as_the_escape(self):
        self.assertIn("\nCOLLISION_O3 ?= 1\n", MAKEFILE)   # ?= : a make argument or environment value (=0) still wins
        self.assertNotIn("COLLISION_O3 ?= 0", MAKEFILE)
        self.assertIn("COLLISION_O3=0 is the A/B escape", MAKEFILE)

    def test_o3_only_inside_the_switch(self):
        for text, objs in ((MAKEFILE, "$(COLLISION_O3_OBJS)"), (MP, "$(MP_COLLISION_O3_OBJS)")):
            self.assertIn(f"ifeq ($(COLLISION_O3),1)\n{objs}: EXTRA_CFLAGS += -O3\nendif\n", text)
            outside = re.sub(r"ifeq \(\$\((?:COLLISION_O3|MODEL_SUPPORT_O3)\),1\)\n.*?\nendif\n|^#[^\n]*", "", text, flags=re.S | re.M)
            self.assertNotIn("-O3", outside)

    def test_the_five_objects_and_their_stamp(self):
        self.assertIn(f"COLLISION_O3_OBJS = {OBJS}\n", MAKEFILE)
        self.assertIn("$(COLLISION_O3_OBJS): $(COLLISION_O3_STAMP)\n", MAKEFILE)
        self.assertIn('@echo "$(COLLISION_O3)" > $@.tmp', MAKEFILE)
        self.assertIn("MP_COLLISION_O3_OBJS = $(patsubst build/%,build/mp/%,$(COLLISION_O3_OBJS))\n", MP)
        self.assertIn("$(MP_COLLISION_O3_OBJS): $(COLLISION_O3_STAMP)\n", MP)
        cold = " ".join(re.findall(r"^COLD_OBJS \+?= (.*)$", MAKEFILE, re.M))
        for obj in OBJS.split():
            self.assertNotIn(obj, cold)   # -Os on a cold object would fight the -O3


if __name__ == "__main__":
    unittest.main()
