"""hs sound_class_set_gain inside baked scenes (FEATURE_GAPS F33 / the per-loop sound class). OpenCE sound/sound_classes.c: every class whose name contains the string gets the desired gain
over `ticks`. The sfx module now scales every one shot and loop by its entry's class (entries[].flags >> 8 = OpenCE's sound_class_names index), sndclass_frame moves the gains with the
frame time, and a baked scene sets them through the new cinematics.bin op SOUND_CLASS (38; arg = index into SCENE_SOUND_CLASSES). The scene hands its classes back at its end."""
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))


def read(name):
    return (ROOT / name).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


class Table(unittest.TestCase):
    def test_python_and_c_class_tables_agree(self):
        import build_cinematics as bc
        c = read("src/cinematic.c")
        block = c[c.index("static const char *const scene_sound_classes[]"):]
        block = block[:block.index("};")]
        in_c = tuple(re.findall(r'"([a-z_]*)"', block))
        self.assertEqual(tuple(bc.SCENE_SOUND_CLASSES), in_c)
        self.assertIn("e->arg >= %d" % len(in_c), c)   # the validator's bound is the table's length

    def test_every_scene_class_matches_a_named_class(self):
        import build_cinematics as bc
        sc = read("src/sndclass.c")
        names = set(re.findall(r'"([a-z_]+)"', sc[sc.index("static const char *const names"):sc.index("static float gain")]))
        for klass in bc.SCENE_SOUND_CLASSES:
            if klass:
                self.assertTrue(any(klass in n for n in names), klass)


class Wiring(unittest.TestCase):
    def test_runtime(self):
        level = read("src/level.c")
        self.assertIn("else if(event.type==CINEMATIC_SOUND_CLASS)", level)
        self.assertIn("sndclass_save(cine_class_before);cine_class_saved=1;", level)
        self.assertIn("if(cine_class_saved) sndclass_restore(cine_class_before,15);", level)
        self.assertIn("SOUND_CLASS = 38", read("tools/assets/build_cinematics.py"))
        self.assertIn("case OP_SOUND_CLASS:", read("src/cinematic.c"))

    def test_the_c10_table_has_no_missing_gain_row(self):
        doc = read("docs/cutscenes/c10_x50.md")
        rows = [l for l in doc.split("\n") if "sound_class_set_gain" in l and l.startswith("|")]
        self.assertGreater(len(rows), 60)
        self.assertFalse([l for l in rows if "MISSING" in l])


if __name__ == "__main__":
    unittest.main()
