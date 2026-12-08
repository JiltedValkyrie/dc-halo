"""OUTPOST story pictures (docs/archive/outpost/OUTPOST_STORY_ART.md; tools/assets/story_art.py -> story_art.pak; src/outpost_story_art.h / .c / _dc.c). Halo: DCE DEPARTURE, not OpenCE.

The converter with synthetic pictures (always) and with her real ones in docs/images/outpost (when they are there: they are not committed), the host test of the
C side (the pack's head, the picture each scroll position shows, the window), the motion table against the doc's "Pan:" lines, the disc budget, and text pins for
the hooks a boot would miss. Run: python tests/test_story_art.py"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import story_art as sa  # noqa: E402
import build_credits_art as cba  # noqa: E402
import outpost_story  # noqa: E402

CC = shutil.which(os.environ.get("CC", "gcc")) or shutil.which("cc")
DOC = ROOT / "docs" / "archive" / "outpost" / "OUTPOST_STORY_ART.md"


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


def painting(w=1600, h=900, seed=1):
    """A 16:9 test picture: a dark gradient with a bright block on the right (the subject)."""
    y, x = np.mgrid[0:h, 0:w]
    a = np.stack([x * 255 // w, y * 255 // h, np.full((h, w), 60)], -1).astype(np.uint8)
    a[h // 3:2 * h // 3, int(w * 0.7):int(w * 0.85)] = (230, 190, 120)
    return Image.fromarray(a, "RGB")


class Converter(unittest.TestCase):
    def test_codes_and_motion(self):
        self.assertEqual(len(sa.CODES), 43)
        self.assertEqual(set(sa.MOTION), set(sa.CODES))
        for code, (motion, focus) in sa.MOTION.items():
            self.assertIn(motion, ("pan_lr", "pan_rl", "zoom_in", "zoom_out"), code)
            self.assertIn(focus, (sa.LEFT, sa.RIGHT), code)

    def test_sources_prefer_png_any_case(self):
        with tempfile.TemporaryDirectory() as t:
            for name in ("OPEN-2.jpg", "OPEN-2.png", "c05.JPEG", "END-8.jpg", "notes.txt", "C99.png"):
                (Path(t) / name).write_bytes(b"x")
            found = sa.find_sources(t)
            self.assertEqual(list(found), ["OPEN-2", "C05", "END-8"])   # story order, only the doc's codes
            self.assertEqual(found["OPEN-2"].name, "OPEN-2.png")
            self.assertEqual(found["C05"].name, "c05.JPEG")
        self.assertEqual(sa.find_sources(Path(t) / "missing"), {})

    def test_crop_16_9(self):
        self.assertEqual(sa.crop_16_9(Image.new("RGB", (1920, 1080))).size, (1920, 1080))
        self.assertEqual(sa.crop_16_9(Image.new("RGB", (2000, 1080))).size, (1920, 1080))
        self.assertEqual(sa.crop_16_9(Image.new("RGB", (1920, 1200))).size, (1920, 1080))

    def test_windows_are_4_3_on_screen(self):
        for code in sa.CODES:
            for w in sa.windows(code):
                self.assertTrue(cba.window_ok(w), code)
                self.assertAlmostEqual(w[2] * 16 / (w[3] * 9), 4 / 3, places=3)   # the squeeze undone: the screen's shape in the painting
            motion = sa.MOTION[code][0]
            a, b = sa.windows(code)
            if motion == "pan_lr":
                self.assertLess(a[0], b[0])
            elif motion == "pan_rl":
                self.assertGreater(a[0], b[0])
            elif motion == "zoom_in":
                self.assertGreater(a[2], b[2])
            else:
                self.assertLess(a[2], b[2])

    def test_pack_round_trip(self):
        with tempfile.TemporaryDirectory() as t:
            src = Path(t) / "src"
            src.mkdir()
            painting().save(src / "C03.png")
            painting(1920, 1200, 2).convert("RGB").save(src / "END-2.jpg", quality=90)
            data = sa.build(src, Path(t) / "story_art.pak", log=lambda *_: None)
            rows = sa.parse(data)
            self.assertEqual([r["name"] for r in rows], ["C03", "END-2"])
            self.assertEqual(len(data), sa.pack_bytes_for(2))
            for r in rows:
                self.assertEqual((r["w"], r["h"], r["fmt"], r["length"]), (512, 512, cba.FMT_VQ, 67584))
                self.assertEqual((r["start"], r["end"]), sa.windows(r["name"]))
            bad = bytearray(data)
            bad[0:4] = b"DCCA"
            with self.assertRaises(ValueError):
                sa.parse(bytes(bad))
            self.assertIsNone(sa.build(Path(t) / "empty", Path(t) / "none.pak", log=lambda *_: None))
            self.assertFalse((Path(t) / "none.pak").exists())

    def test_budget(self):
        """All 43 pictures: 2,907,872 bytes (2.77 MiB, 1,420 sectors) on each disc; one picture is 67,584 bytes of video memory."""
        self.assertEqual(cba.blob_bytes(cba.FMT_VQ, 512, 512), 67584)
        self.assertEqual(sa.pack_bytes_for(43), 2907872)
        self.assertLess(sa.pack_bytes_for(43), 3 << 20)

    @unittest.skipUnless(sa.find_sources(), "her pictures are not in docs/images/outpost (they are not committed)")
    def test_her_pictures(self):
        found = sa.find_sources()
        code, path = next(iter(found.items()))
        r = sa.convert(code, path)
        self.assertEqual(len(r["blob"]), 67584)
        self.assertGreater(r["psnr"], 26.0, f"{code}: VQ {r['psnr']:.1f} dB")


class DocMotion(unittest.TestCase):
    @unittest.skipUnless(DOC.exists(), "docs/archive/outpost/OUTPOST_STORY_ART.md is not here")
    def test_motion_matches_the_doc(self):
        text = DOC.read_text(encoding="utf-8")
        seen = 0
        for m in re.finditer(r"^### (OPEN-\d|C\d\d|END-\d)\b.*?\n- \*\*Pan:\*\* ([^\n]*)", text, re.M | re.S):
            code, pan = m.group(1), m.group(2).lower()
            motion = "zoom_in" if "zoom in" in pan else "zoom_out" if "zoom out" in pan else "pan_lr" if "left to right" in pan else "pan_rl" if "right to left" in pan else None
            self.assertEqual(sa.MOTION[code][0], motion, f"{code}: {pan}")
            seen += 1
        self.assertEqual(seen, 43)


@unittest.skipUnless(CC, "needs a C compiler")
class Host(unittest.TestCase):
    def test_c_side(self):
        with tempfile.TemporaryDirectory() as t:
            src = Path(t) / "src"
            src.mkdir()
            painting().save(src / "OPEN-1.png")
            painting(seed=3).save(src / "C27.png")
            pak = Path(t) / "story_art.pak"
            sa.build(src, pak, log=lambda *_: None)
            story = Path(t) / "outpost_story.bin"
            story.write_bytes(outpost_story.story_bytes())
            exe = Path(t) / "t.exe"
            subprocess.run([CC, "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/outpost_story_art_test.c"), str(ROOT / "src/outpost_story_art.c"), str(ROOT / "src/credits_art.c"),
                            str(ROOT / "src/outpost_intro_text.c"), "-o", str(exe), "-lm"], check=True)
            out = subprocess.run([str(exe), str(pak), str(story)], capture_output=True, text=True)
        self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
        self.assertIn("outpost_story_art_test: ok", out.stdout)


class Pins(unittest.TestCase):
    def test_reader_and_opening_hooks(self):
        play = read("src/outpost_intro_play.c")
        self.assertEqual(play.count("sink.art = oi_art;"), 2)                      # both pages draw the picture through the sink
        self.assertIn("osa_page_open(OSA_DOC_OPENING, &outpost_docs[0]", play)     # the opening: OPEN-1 .. OPEN-8
        self.assertIn("const unsigned doc = osa_take_doc();", play)               # the reader: the document main.c selected (its song too: outpost_reader_music.h)
        self.assertIn("osa_page_open(doc, d, r.y);", play)
        self.assertEqual(play.count("osa_page_close();"), 2)                      # video memory back when either page ends
        self.assertEqual(play.count("osa_page_frame("), 2)
        intro = read("src/outpost_intro.h")
        art = intro.index("sink->art(s->user, alpha)")
        self.assertLess(intro.index("outpost_intro_backdrop(sink, t, alpha);"), art)   # over the stars ...
        self.assertLess(art, intro.index("s->rect(s->user, 0, 0, CREDITS_COLUMN_SOLID"))   # ... under the column's scrim

    def test_menu_hooks(self):
        main = read("src/main.c")
        self.assertIn("osa_menu_want(OUTPOST_RELEASE && menu.page == PAGE_OP_BRIEFING ? (unsigned)menu.brief_n : 0u);", main)
        sel = main.index("osa_select_doc((unsigned)menu.story_doc);")
        self.assertLess(sel, main.index("level_outpost_reader_doc(&menu.video,&story_doc.doc"))
        scene = read("src/scene.c")
        shutdown = scene[scene.index("void scene_shutdown(void)"):]
        self.assertIn("osa_menu_release();", shutdown[:shutdown.index("\n}\n")])     # before the menu's video memory is reused by a level
        render = scene[scene.index("void scene_render("):]
        self.assertLess(render.index("osa_menu_draw(x_off,x_squeeze);"), render.index("quad(&ui_header"))   # under the menu frame

    def test_dc_side(self):
        dc = read("src/outpost_story_art_dc.c")
        self.assertIn("OSA_MENU_SPARE", dc)                   # the menu never takes the last of its pool
        self.assertIn("PVR_TXRFMT_VQ_ENABLE", dc)
        self.assertNotIn("discio_route.h", dc)                # streams beside the music, as credits_art_load.c
        self.assertIn("#define OSA_PATH \"/cd/story_art.pak\"", read("src/outpost_story_art.h"))

    def test_staged_to_both_discs(self):
        bm = read("tools/assets/build_map.py")
        self.assertIn("stage_story_art(disc)", bm)
        sys.path.insert(0, str(ROOT / "tools"))
        import stage_discs
        self.assertTrue(stage_discs.root_on_disc("story_art.pak", 1) and stage_discs.root_on_disc("story_art.pak", 2))


if __name__ == "__main__":
    unittest.main()
