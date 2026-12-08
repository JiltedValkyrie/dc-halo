"""The HUD "?" (FEATURE_GAPS F-HUD-QMARK): tests/hud_help_test.c over the real baked help (player_help_text_<map>) and hud messages tags of the ten campaign maps."""
import os
import shutil
import struct
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MAPS = ("a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40")


def blobs(map_dir):
    """(kind, bytes): 0 the player_help_text ustr, 1 the level's hud messages; tagindex.bin / tags.pak as hud_game.c find_tag reads them."""
    index, pak = (map_dir / "tagindex.bin").read_bytes(), (map_dir / "tags.pak").read_bytes()
    names = {}
    for i in range(struct.unpack_from("<I", index, 4)[0]):
        off = struct.unpack_from("<I", index, 8 + i * 12 + 4)[0]
        names[i] = (index[8 + i * 12:12 + i * 12], index[off:index.index(b"\0", off)].decode("latin-1"))
    data = {}
    for i in range(struct.unpack_from("<I", pak, 4)[0]):
        tag, _cls, off, size = struct.unpack_from("<I4sII", pak, 8 + i * 16)
        data[tag] = pak[off:off + size]
    want = {("rtsu", "ui\\shell\\solo_game\\player_help\\player_help_text_" + map_dir.name): 0, (" tmh", "levels\\%s\\hud messages" % map_dir.name): 1}
    for tag, (cls, name) in names.items():
        kind = want.get((cls.decode("latin-1"), name))
        if kind is not None and tag in data:
            yield kind, data[tag]


class HudHelpTests(unittest.TestCase):
    def test_no_question_marks_in_baked_help_and_messages(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        dirs = [ROOT / "assets_build" / m for m in MAPS]
        if not all((d / "tags.pak").exists() and (d / "tagindex.bin").exists() for d in dirs):
            self.skipTest("assets_build campaign tags missing")
        with tempfile.TemporaryDirectory() as tmp:
            rec = Path(tmp) / "blobs.bin"
            with rec.open("wb") as f:
                for d in dirs:
                    for kind, b in blobs(d):
                        f.write(struct.pack("<B7sI", kind, d.name.encode(), len(b)) + b)
            exe = Path(tmp) / "t.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-ffast-math", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/hud_help_test.c"),
                            *[str(ROOT / "src" / s) for s in ("hud_help.c", "hud_layout.c", "controls.c")], "-lm", "-o", str(exe)], check=True)
            r = subprocess.run([str(exe), str(rec)], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stdout[-4000:])
            self.assertIn("ok", r.stdout)

    def test_game_uses_the_shared_paths(self):
        game = (ROOT / "src/hud_game.c").read_text(encoding="utf-8")
        self.assertIn("hud_help_expand(text, length, controls_map, out, cap)", game)
        self.assertIn("hud_ascii_unit(c, a)", game)
        self.assertNotIn("c == 0xbb ? '>'", game)
        self.assertNotIn("char label[40] = \"?\"", game)


if __name__ == "__main__":
    unittest.main()
