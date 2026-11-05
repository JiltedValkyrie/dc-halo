"""CINE CHIEF row (F-CINE-CHIEF-STAR, 2026-11-05): a PARITYTEST / SERIAL_VERBOSE image prints one row per change of the baked scene Chief's movie star, near tier and draw mode
(src/level.c cine_chief_row), with the clip blend, parent and attached children. Source pins: compiled out of every other image, the opaque pass only, one row per change, never a row a frame."""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")


def helper():
    start = LEVEL.index("static void cine_chief_row(")
    return LEVEL[start:LEVEL.index("\n}\n", start)]


class CineChiefRow(unittest.TestCase):
    def test_every_piece_is_inside_serial_verbose(self):
        lines = LEVEL.split("\n")
        depth = 0
        for number, line in enumerate(lines, 1):
            if re.match(r"\s*#\s*if(def|ndef)?\b", line):
                depth += 1 if "SERIAL_VERBOSE" in line or depth else 0
            elif re.match(r"\s*#\s*endif\b", line) and depth:
                depth -= 1
            if "cine_chief_row(" in line or "cine_row_obj" in line or "cine_row_tick" in line:
                self.assertGreater(depth, 0, "line %d is outside #if SERIAL_VERBOSE: %s" % (number, line.strip()))

    def test_calls_are_the_opaque_pass_only(self):
        calls = [line for line in LEVEL.split("\n") if "cine_chief_row(m, pl," in line]
        self.assertEqual(3, len(calls))   # the card, none and drawn sites
        self.assertTrue(all("!translucent" in line for line in calls), calls)

    def test_one_row_per_change(self):
        body = helper()
        self.assertEqual(1, body.count("printf("))
        for field in ("star", "tier", "mode", "rep", "lod", "obj", "detach", "parent", "kids", "kid"):
            self.assertIn("last->%s ==" % field, body)
        self.assertIn("last->blend == (w6 != 0)", body)   # the blend row prints on its start and end, never each of its 5 ticks
        self.assertIn("if (same) return;", body)
        self.assertIn('"CINE CHIEF tick', body)

    def test_one_cache_entry_per_slot_never_shared(self):
        # a search over a few shared entries let two Chiefs trade the last one and print both rows every frame (review of A v2, serial costs 94 ms a KB)
        body = helper()
        self.assertIn("cine_row_last[CINE_ROW_MAX]", LEVEL)
        self.assertIn("&cine_row_last[slot]", body)
        self.assertNotIn("while (", body)
        self.assertNotIn("cine_row_last[4]", LEVEL)

    def test_the_row_table_covers_every_cutscene_actor_slot(self):
        self.assertIn("#define CINE_ROW_MAX CINEMATIC_MAX_ACTORS", LEVEL)
        self.assertNotIn("#define CINE_ROW_MAX 64", LEVEL)

    def test_the_slot_object_is_recorded_where_the_placement_is_built(self):
        start = LEVEL.index("static int cinematic_models(")
        body = LEVEL[start:LEVEL.index("\n}\n", start)]
        self.assertIn("cine_row_obj[i]=a->object_index", body)
        self.assertIn("cine_row_tick=(int32_t)(frame->elapsed*30.0f+0.5f)", body)


class CineShakeOff(unittest.TestCase):
    def test_default_off_and_only_in_a_serial_verbose_image(self):
        self.assertIn("#ifndef CINE_SHAKE_OFF\n#define CINE_SHAKE_OFF 0", LEVEL)
        self.assertEqual(2, LEVEL.count("#if SERIAL_VERBOSE && CINE_SHAKE_OFF"))   # set_camera, the scene start row
        start = LEVEL.index("static void set_camera(void) {")
        body = LEVEL[start:LEVEL.index("\n}\n", start)]
        guard = body.index("#if SERIAL_VERBOSE && CINE_SHAKE_OFF")
        self.assertIn("if (cinema_mode) shake = 0.0f;", body[guard:])
        self.assertLess(body.index("float shake = "), guard)
        self.assertLess(guard, body.index("if(shake > 0.0f)"))

    def test_one_row_at_the_scene_start(self):
        scene = LEVEL[LEVEL.index("static int play_campaign_scene("):]
        at = scene.index('printf("CINE SHAKE OFF: scene %u')
        self.assertLess(scene.index("memset(cine_watch_seen"), at)
        self.assertLess(at, scene.index("preload_scene_models(scene,frame->bsp)"))
        self.assertEqual(1, LEVEL.count("CINE SHAKE OFF:"))


class CineShakeOffBuildHook(unittest.TestCase):
    """Makefile / mk/mp.mk var CINE_SHAKE_OFF: level.o only, own stamp, honoured only with SERIAL_VERBOSE (a release level.o gets -DCINE_SHAKE_OFF=0, the source default)."""
    def test_makefile(self):
        make = (ROOT / "Makefile").read_text(encoding="utf-8")
        self.assertIn("CINE_SHAKE_OFF ?= 0", make)
        self.assertIn("CINE_SHAKE_OFF_NOW = $(if $(filter 1,$(SERIAL_VERBOSE)),$(if $(filter 1,$(CINE_SHAKE_OFF)),1,0),0)", make)
        self.assertIn("build/level.o: $(CINE_SHAKE_STAMP)", make)
        self.assertIn("build/level.o: EXTRA_CFLAGS += -DCINE_SHAKE_OFF=$(CINE_SHAKE_OFF_NOW)", make)
        self.assertEqual(1, make.count("-DCINE_SHAKE_OFF="))

    def test_mp_makefile(self):
        mp = (ROOT / "mk/mp.mk").read_text(encoding="utf-8")
        self.assertIn("MP_CINE_SHAKE_OFF_NOW = $(if $(filter 1,$(MP_SERIAL_VERBOSE)),$(if $(filter 1,$(CINE_SHAKE_OFF)),1,0),0)", mp)
        self.assertIn("build/mp/level.o: $(MP_CINE_SHAKE_STAMP)", mp)
        self.assertIn("build/mp/level.o: EXTRA_CFLAGS += -DCINE_SHAKE_OFF=$(MP_CINE_SHAKE_OFF_NOW)", mp)
        self.assertEqual(1, mp.count("-DCINE_SHAKE_OFF="))
        clean = mp[mp.index("mp-clean:"):]
        self.assertIn("$(MP_CINE_SHAKE_STAMP)", clean[:clean.index("\n\n")])   # mp-clean removes the stamp like MP_SERIAL_STAMP


if __name__ == "__main__":
    unittest.main()
