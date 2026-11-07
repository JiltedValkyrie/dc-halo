"""unit_custom_animation_at_frame in a baked scene (c10 x50: Chief and Mendoza start their x50 clips at frame 350 / 30 / 50). OpenCE units.c:2361-2371 starts the user animation, then sets
frame_index = frame when 0 <= frame < frame_count; build_cinematics emits ANIMATION with value[1] = that start frame (as scenery_animation_start_at_frame) and the clip ends that many ticks
earlier. docs/cutscenes/c10_x50.md (cinematic_table.py) lists the five statements as CONFIRMED rows with an ANIMATION op."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(name):
    return (ROOT / name).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


class AtFrame(unittest.TestCase):
    def test_compiler(self):
        src = read("tools/assets/build_cinematics.py")
        self.assertIn('elif name in ("custom_animation", "unit_custom_animation_at_frame") and self.animations:', src)
        self.assertIn('start = int(val(4)) if name == "unit_custom_animation_at_frame" else 0', src)
        self.assertIn("if not 0 <= start < frames:", src)
        self.assertIn("self.animation_end[index] = self.tick + frames - start - 1", src)

    def test_the_table_has_no_missing_at_frame_row(self):
        doc = read("docs/cutscenes/c10_x50.md")
        rows = [l for l in doc.split("\n") if "unit_custom_animation_at_frame" in l and l.startswith("|")]
        self.assertEqual(5, len(rows))
        for row in rows:
            self.assertIn("ANIMATION", row)
            self.assertNotIn("MISSING", row)


if __name__ == "__main__":
    unittest.main()
