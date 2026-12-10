"""Name tags and typing dots over the allies (src/firefight_tags.h, level.c firefight_tags_draw, firefight_chat.h ffc_bot_typing). Halo: DCE DEPARTURE, not OpenCE (Halo 2 floats names over allies;
CE does not). The host test runs the projection, the rule, the cap, the dot phase, the drawing and the chat's "about to type" state with the real fonts; the pins cover the wiring and the texts a boot
would miss. Run: python tests/test_firefight_tags.py"""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PACK = ROOT / "assets_build" / "menu" / "fonts.pak"
CC = shutil.which(os.environ.get("CC", "gcc")) or shutil.which("cc")


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


@unittest.skipUnless(CC and PACK.exists(), "needs a compiler and assets_build/menu/fonts.pak")
class Host(unittest.TestCase):
    def test_tags_and_dots(self):
        with tempfile.TemporaryDirectory() as t:
            exe = Path(t) / "t.exe"
            subprocess.run([CC, "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), "-I", str(ROOT / "third_party/SH4DER-PVR/include"),
                            str(ROOT / "tests/firefight_tags_test.c"), str(ROOT / "src/menu_widgets.c"), str(ROOT / "src/lang.c"), str(ROOT / "src/font.c"), str(ROOT / "src/controls.c"), "-o", str(exe), "-lm"], check=True)
            out = subprocess.run([str(exe), str(PACK)], capture_output=True, text=True)
        self.assertEqual(out.returncode, 0, out.stdout)
        self.assertIn("firefight_tags_test: ok", out.stdout)


class Pins(unittest.TestCase):
    def test_the_hook(self):
        level = read("src/level.c")
        m = re.search(r"static void firefight_tags_draw\(void\) \{\n(.*?)\n\}\n", level, re.S)
        self.assertIsNotNone(m)
        body = m.group(1)
        for needle in ("if (!ff_allies_ready) return;", "ffc_bot_typing(&ff.chat, (int)i)", "ffc_player_typing(&ff.chat)", "ff_tp_active() && chase_view_on", "fft_collect(", "fft_draw(gallery_mw()",
                       "b->state != FFA_ALIVE && b->state != FFA_DOWNED", "ob_bodies[ff_slot[i].body].cls", "ffa_argb((int)i + 1)", "hud_get_aspect()"):
            self.assertIn(needle, body, needle)
        hud = re.search(r"static void firefight_hud\(void\) \{\n(.*?)\n\}\n", level, re.S).group(1)
        self.assertLess(hud.index("if (ff.report_on) {"), hud.index("firefight_tags_draw();"))   # never over the CARNAGE REPORT
        self.assertLess(hud.index("firefight_tags_draw();"), hud.index("ffc_draw(gallery_mw(), &ff.chat,"))
        self.assertNotIn("coll_trace", body)   # no occlusion test: documented

    def test_the_header_is_pure_and_documented(self):
        header = read("src/firefight_tags.h")
        for word in ("#include <sh4zam/shz_sh4zam.h>", "shz_vec3_dot", "shz_invf", "shz_sqrtf"):
            self.assertIn(word, header, word)
        self.assertNotIn("kos.h", header)
        self.assertNotIn("pvr_", header)
        fade_from = re.search(r"#define FFT_FADE_FROM ([\d.]+)f", header).group(1)
        far = re.search(r"#define FFT_FAR ([\d.]+)f", header).group(1)
        cap = re.search(r"#define FFT_MAX_TAGS (\d+)", header).group(1)
        readme = " ".join(read("docs/GAME_GUIDE.md").split())
        layout = " ".join(read("docs/archive/ui/MENU_LAYOUT.md").split()) if (ROOT / "docs/archive/ui/MENU_LAYOUT.md").exists() else ""
        self.assertIn("NAME TAGS", readme)
        self.assertIn("TYPING DOTS", readme)
        # player text is metres (1 wu = 3.048 m, AGENTS.md): 18 wu = 55 m full strength, 30 wu = 91 m gone
        self.assertIn("up to %d m" % round(float(fade_from) * 3.048), readme)
        self.assertIn("fades out by %d m" % round(float(far) * 3.048), readme)
        self.assertIn("At most %s tags" % cap, readme)
        if layout:
            self.assertIn("OUTPOST FIREFIGHT NAME TAGS", layout)
            self.assertIn("to 0 at %d wu" % int(float(far)), layout)
        for doc in (readme, " ".join(read("docs/CONTROLS.md").split())) + ((layout,) if layout else ()):
            for secret in ("Itagaki", "jiggle", "Halo 2 Chief"):
                self.assertNotIn(secret, doc)
        self.assertIn("Name tags and typing dots", read("docs/CONTROLS.md"))

    def test_the_chat_state_is_the_chats(self):
        chat = read("src/firefight_chat.h")
        self.assertIn("static inline int ffc_bot_typing(const ffc_t *c, int bot)", chat)
        self.assertIn("static inline int ffc_player_typing(const ffc_t *c)", chat)
        self.assertNotIn("typing_s", chat)   # no new timer


if __name__ == "__main__":
    unittest.main()
