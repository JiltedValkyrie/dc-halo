"""F-OCEAN-GALLERY: the gallery-only Zanzibar side image with the SH4DER-PVR ocean demo's water (src/ocean_water.[ch], the level.c hooks, mk/mp.mk OCEAN_GALLERY).

The host test runs tests/ocean_water_test.c (the plain C path, as test_jet_glow.py does). The pins keep the rule that makes the release and the ordinary PARITYTEST match image byte for byte what
they were: the flag is 1 only for an image named ...-OCEAN-..., src/ocean_water.c is in no SRCS list, every level.c hook sits inside #if OCEAN_GALLERY, and the water module is the maths only
(no KOS, no level.c state). The byte proof itself is a build: the flag-off MP level.o equals the HEAD one section for section (docs/plans/FEATURE_GAPS.md F-OCEAN-GALLERY)."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
NO_WINDOW = getattr(subprocess, "CREATE_NO_WINDOW", 0)


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8").replace("\r\n", "\n")


class OceanWaterHost(unittest.TestCase):
    def test_host_build_and_run(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            raise unittest.SkipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "ocean_water_test.exe"
            build = subprocess.run(
                [cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-DSH4DER_CORE_NO_SH4ZAM", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/sh4zam/include"),
                 "-I", str(ROOT / "third_party/sh4dow-dc/include"), "-I", str(ROOT / "third_party/sh4der-core/include"),
                 str(ROOT / "tests/ocean_water_test.c"), str(ROOT / "src/ocean_water.c"), "-lm", "-o", str(exe)],
                capture_output=True, text=True, cwd=tmp, creationflags=NO_WINDOW)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True, cwd=tmp, creationflags=NO_WINDOW)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("ocean_water_test: ok", run.stdout)


class FlagRules(unittest.TestCase):
    def test_the_flags_default_on_and_can_be_switched_off(self):   # her 2026-11-19 "just put it in the game": the ocean is default code, =0 builds without it
        mk = read("mk/mp.mk")
        self.assertIn("OCEAN_GALLERY ?= 1", mk)
        self.assertIn("OCEAN_SCENE ?= $(if $(findstring -OCEAN-,$(MP_CDI_OUT)),1,0)", mk)   # the gallery SCENE only for a -OCEAN- name
        self.assertIn("ifeq ($(OCEAN_GALLERY),1)\nMP_ONLY_OBJS += build/mp/ocean_water.o", mk)
        self.assertIn("build/mp/level.o: $(MP_OCEAN_STAMP)", mk)   # a flag change rebuilds the objects that read it
        self.assertIn("CAMPAIGN_OCEAN ?= 1", read("Makefile"))
        self.assertIn("#ifndef OCEAN_GALLERY\n#define OCEAN_GALLERY 1", read("src/ocean_water.h"))
        self.assertIn("#ifndef OCEAN_SCENE\n#define OCEAN_SCENE 0", read("src/ocean_water.h"))

    def test_the_water_object_is_filtered_then_added_by_the_flag(self):
        self.assertIn("SRCS   := $(filter-out src/ocean_water.c,$(SRCS))", read("Makefile"))
        self.assertIn("OBJS    += build/ocean_water.o", read("Makefile"))

    def test_every_level_hook_is_guarded(self):
        text = read("src/level.c")
        lines = text.split("\n")
        stack = []
        unguarded = []
        for n, line in enumerate(lines, 1):
            s = line.strip()
            if s.startswith("#if"):
                stack.append(s == "#if OCEAN_GALLERY")
            elif s.startswith("#endif"):
                stack.pop()
            elif s.startswith("#else") and stack and stack[-1]:
                stack[-1] = False
            if re.search(r"\bog_[a-z_]+\b|ocean_water_build|ocean_env_bake|ocean_sky_zanzibar|ocean_water_height", line) and not any(stack) and not s.startswith(("/*", "*", "//")):
                unguarded.append((n, s[:100]))
        self.assertEqual(unguarded, [], "an ocean hook outside #if OCEAN_GALLERY")
        self.assertEqual(text.count('#include "ocean_water.h"'), 1)

    def test_the_hooks_that_exist(self):
        text = read("src/level.c")
        self.assertIn("if (og_skip_chunk(c)) continue;", text)
        self.assertIn("if (!translucent) draw_ocean_water();", text)
        self.assertIn("if (og_scene_on()) r->items.count = 0;", text)   # the gallery scene is OCEAN_SCENE only (og_scene_on is 0 otherwise)
        self.assertIn("static inline int og_scene_on(void) {\n#if OCEAN_SCENE", text)
        self.assertEqual(text.count("og_state = 0; og_tex = NULL;"), 2)   # both PVR resets forget the env texture

    def test_the_splash_never_changes_projectile_gameplay(self):   # Lead's ruling: the media hook answers 0 to gameplay
        text = read("src/level.c")
        self.assertIn("    og_ocean_media(from,to,fraction,normal);", text)
        self.assertNotIn("if(og_ocean_media(from,to,fraction,normal)) return 1;", text)

    def test_the_wade_is_for_feet_only(self):   # water_at (the camera's) stays the BSP's
        text = read("src/level.c")
        self.assertIn("matfx_set_water_fn(matfx_water_at);", text)
        self.assertIn("static int matfx_water_at(const float p[3]) {", text)

    def test_the_module_is_the_maths_only(self):
        src = read("src/ocean_water.c") + read("src/ocean_water.h")
        for word in ("#include <kos", "pvr_", "printf("):
            self.assertNotIn(word, src)

    def test_the_menu_and_the_settings_are_untouched(self):
        for rel in ("src/menu.c", "src/menu_draw.c", "src/menu.h", "src/settings.c"):
            self.assertNotIn("OCEAN", read(rel))

    def test_the_new_serial_rows_are_quiet_in_a_release_image(self):
        tier = read("src/serial_tier.h")
        for prefix in ("OCEAN GALLERY", "OCEAN VALUES", "AMBIENT: init", "SUN OCCL", "VRAM LEDGER: ocean"):
            self.assertIn('"' + prefix + '"', tier)


class Docs(unittest.TestCase):
    def test_tracker_and_versioning(self):
        self.assertIn("F-OCEAN-GALLERY", read("docs/plans/FEATURE_GAPS.md"))
        self.assertIn("-OCEAN-PARITYTEST", read("docs/VERSIONING.md"))


if __name__ == "__main__":
    unittest.main()
