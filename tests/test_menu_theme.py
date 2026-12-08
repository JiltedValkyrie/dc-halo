"""F-THEME-DOSSIER: the theme table holds only during a menu page."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PACK = ROOT / "assets_build/menu/fonts.pak"
MSYS_GCC = Path("C:/msys64/mingw64/bin/gcc.exe")


class MenuTheme(unittest.TestCase):
    def test_widgets_fall_back_after_a_page(self):
        cc = shutil.which(os.environ.get("CC", "gcc")) or (str(MSYS_GCC) if MSYS_GCC.exists() else None)
        if not cc:
            self.skipTest("no gcc")
        if not PACK.exists():
            self.skipTest("needs the font pack")
        env = dict(os.environ, PATH=str(Path(cc).parent) + os.pathsep + os.environ.get("PATH", ""))
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "t.exe"
            subprocess.run([cc, "-std=c11", "-fasm", "-w", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/menu_theme_test.c"),
                            *[str(ROOT / "src" / s) for s in ("menu_draw.c", "menu_widgets.c", "menu_sink_frame.c", "font.c", "menu.c", "lang.c", "controls.c", "map.c", "video_costs.c")],
                            "-o", str(exe), "-lm"], check=True, env=env)
            result = subprocess.run([str(exe), str(PACK)], capture_output=True, text=True, env=env)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_scene_reads_the_wash_copy(self):
        scene = (ROOT / "src/scene.c").read_text(encoding="utf-8")
        self.assertIn("mw_wash_theme->wash_rgb", scene)
        self.assertNotIn("mw_theme->", scene)

    def test_memory_figures_set_as_one_pair(self):
        """level.c: menu_memory (DOSSIER VIDEO MEMORY) is written in one place, the HEAP after load row, pool and free together (Parity 11-03: level_pvr_start runs for credits / cutscenes too)."""
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        writes = [line for line in level.splitlines() if "menu_memory" in line and "=" in line and not line.lstrip().startswith(("/*", "*", "#"))]
        self.assertEqual(len(writes), 1, writes)
        self.assertIn("menu_memory=(menu_memory_t){ (uint32_t)(ram_free/1024), (uint32_t)(vram_pool/1024), (uint32_t)(pvr_mem_available()/1024) };", writes[0])
        heap = level.index("HEAP after load: free")
        self.assertLess(abs(level.index(writes[0].strip()) - heap), 600)   # beside the gate's row


if __name__ == "__main__":
    unittest.main()
