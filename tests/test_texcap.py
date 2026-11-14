"""Performance texture cap: host test of src/texcap.h and the level.c wiring (actors + landscape only); no assets needed."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class TexCapTests(unittest.TestCase):
    def test_texcap(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"),
                            str(ROOT / "tests/texcap_test.c"), "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True, check=True, cwd=ROOT).stdout
        self.assertIn("texcap_test: ok", out)
        self.assertNotIn("FAIL", out)

    def level(self):
        return (ROOT / "src/level.c").read_text(encoding="utf8")

    def test_only_performance_preset_turns_it_on(self):
        text = self.level()
        self.assertIn("tex_cap_on = video && (video_preset_of(saved) == VIDEO_PRESET_PERFORMANCE", text)
        self.assertIn("#define VIDEO_PRESET_PERFORMANCE 0", (ROOT / "src/menu.h").read_text(encoding="utf8"))

    def test_scope_is_actors_and_landscape(self):
        text = self.level()
        self.assertNotIn("tex_cap_bypass", text)
        self.assertNotIn("texture_for_sky", text)
        # landscape: the BSP material base maps, preload and the lazy draw paths
        # Five BSP chunk sites, all landscape (none HUD/sky/space): draw_list (the lazy base-map draw),
        # draw_detail (detail layer skip test), draw_self_illum (CE fidelity B3 "drawn this frame" test),
        # the env-reflection pass (needs an opaque base), and the planar fog pass (841b4e1, a10a smoke plane).
        self.assertEqual(text.count("texture_land(material_texture["), 7)   # five BSP chunk sites + #103 draw_space_glow (a10_space poa glow pass) + #92 draw_world_pt (the punch-through foliage), landscape chunks only
        self.assertIn('loading_show("Loading level texture", name);\n        texture_land(entry);'.replace("\n", "\r\n" if "\r\n" in text else "\n"), text)
        # actors: character models only
        self.assertIn("m->character ? TEXCAP_SCOPE_ACTOR : TEXCAP_SCOPE_NONE", text)
        self.assertIn("models[i].character && slot<models[i].shaders ? TEXCAP_SCOPE_ACTOR", text)
        # nothing else asks for a scope: HUD, fx sheets, detail layers, sky and space use the plain call
        self.assertEqual(text.count("TEXCAP_SCOPE_LANDSCAPE"), 1)
        self.assertEqual(text.count("TEXCAP_SCOPE_ACTOR"), 2)   # the model draw path and the actor preload, nothing else


if __name__ == "__main__":
    unittest.main()
