"""hs rasterizer_model_ambient_reflection_tint alpha red green blue as OP_MODEL_TINT (40) -> cinematic_frame_t.model_tint (not a10, frozen).
OpenCE: hs/hs.c:11349 -> rasterizer/xbox/rasterizer_xbox_models.c:543-557 stores the four values; :2155-2175 the model pass, while any is > 0, replaces the reflection tint
(and drops the specular); cutscene/cinematics.c:250 zeroes it when a scene ends. The scene renderer's use of the field is level.c's (graphics)."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(name):
    return (ROOT / name).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


class ModelTint(unittest.TestCase):
    def test_compiler(self):
        bc = read("tools/assets/build_cinematics.py")
        self.assertIn("MODEL_TINT = 40", bc)
        self.assertIn('name == "rasterizer_model_ambient_reflection_tint" and MAP != "a10"', bc)
        self.assertIn("self.emit(MODEL_TINT, values=(0.0, 0.0, 0.0, 0.0))", bc)   # cinematic_stop zeroes it (cinematics.c:250)

    def test_runtime(self):
        c = read("src/cinematic.c")
        self.assertIn("OP_MODEL_TINT = 40", c)
        self.assertIn("case OP_MODEL_TINT: memcpy(frame.model_tint, e->value, sizeof(frame.model_tint)); break;", c)
        self.assertIn("e->op == OP_MODEL_TINT && (e->arg || e->aux ||", c)
        self.assertIn("float model_tint[4];", read("src/cinematic.h"))

    def test_census_rows_are_played(self):
        found = 0
        for f in sorted((ROOT / "docs/cutscenes").glob("*.md")):
            if f.name.startswith("a10_"):
                continue
            for line in f.read_text(encoding="utf-8").splitlines():
                if "`(rasterizer_model_ambient_reflection_tint " in line:
                    found += 1
                    self.assertNotIn("| MISSING |", line, (f.name, line))
                    self.assertIn("MODEL_TINT", line)
        self.assertGreaterEqual(found, 12)


if __name__ == "__main__":
    unittest.main()
