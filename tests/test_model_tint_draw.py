"""hs rasterizer_model_ambient_reflection_tint in a baked scene (OpenCE hs/hs.c:14896, rasterizer_xbox_models.c:543 and :2155-2175): while the scene's tint is nonzero the model
env pass takes it as the reflection tint (alpha, red, green, blue) in place of the object's own sample. cinematic.c OP_MODEL_TINT holds it in cinematic_frame()->model_tint."""
import unittest
from pathlib import Path

LEVEL = (Path(__file__).resolve().parents[1] / "src" / "level.c").read_text(encoding="utf-8", errors="replace")


class ModelTintDraw(unittest.TestCase):
    def test_scene_tint_replaces_the_objects_sample(self):
        i = LEVEL.index("static void env_light_update(const model_t *m")
        body = LEVEL[i:LEVEL.index("\n}\n", i)]
        self.assertIn("env_light_update_own(m, pl, L);", body)
        self.assertIn("if (!cinema_mode) return;", body)          # gameplay never takes it
        self.assertIn("fr->model_tint", body)
        self.assertIn("t[0] > 0.0f || t[1] > 0.0f || t[2] > 0.0f || t[3] > 0.0f", body)   # rasterizer_xbox_models.c:2155-2159: any component above 0
        self.assertIn("memcpy(draw_env_light, t, sizeof(draw_env_light));", body)           # alpha, red, green, blue as draw_env_light


if __name__ == "__main__":
    unittest.main()
