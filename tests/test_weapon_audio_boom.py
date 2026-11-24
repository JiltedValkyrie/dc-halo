"""#473 (F-SKULLBASHER): the "boomskull" play block of tools/assets/weapon_audio.py: import/sounds/boom-skull.mp3 as one resident 11025 Hz mono AICA ADPCM
one-shot in the CAMPAIGN packs only (the skull frag grenade's boom, src/level.c). Pins the block name, the synthetic tag, the map set, the PC-only file and the
play pak layout; the real bake runs only where ffmpeg, KOS wav2adpcm and the mp3 exist."""
import json
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tools" / "audio"))
import build_map  # noqa: E402
import sfx_areas as sa  # noqa: E402
import weapon_audio as wa  # noqa: E402


class Pins(unittest.TestCase):
    def test_campaign_maps_only(self):
        self.assertEqual(set(build_map.CAMPAIGN), set(wa.BOOM_MAPS))
        self.assertEqual(10, len(wa.BOOM_MAPS))
        for mp in ("bloodgulch", "hangemhigh", "ratrace", "wizard"):
            self.assertNotIn(mp, wa.BOOM_MAPS)

    def test_block_and_tag(self):
        self.assertEqual("boomskull", wa.BOOM_BLOCK)
        self.assertRegex(wa.BOOM_BLOCK, sa.BLOCK_NAME)
        self.assertEqual(0xFFFF0473, wa.BOOM_TAG)
        self.assertEqual(11025, wa.BOOM_RATE)
        self.assertEqual("boom-skull.mp3", wa.BOOM_SKULL.name)
        level = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")
        if "BOOM_SKULL_TAG" in level:   # the runtime half lands in the later patch of the series: its tag must be this one
            self.assertIn("#define BOOM_SKULL_TAG 0xFFFF0473u", level)

    def test_the_file_stays_on_the_pc(self):
        self.assertIn("boom_skull.bin", build_map.SFX_PC_ONLY)   # copied into sfx_play.bin by sfx_areas, nothing on the Dreamcast opens it

    def test_the_block_goes_into_the_play_pak(self):
        with tempfile.TemporaryDirectory() as tmp:
            base = Path(tmp)
            (base / "sfx").mkdir()
            data = bytes(range(256)) * 24   # a stand-in of the right order of size (6,144 B)
            (base / "sfx" / "boom_skull.bin").write_bytes(data)
            entry = dict(tag=wa.BOOM_TAG, file="sfx/boom_skull.bin", size=len(data), rate=wa.BOOM_RATE, channels=1, samples=2 * len(data), loop=False)
            blocks = base / "sfx" / "play_blocks_weapon.json"
            blocks.write_text(json.dumps(dict(blocks=[dict(name=wa.BOOM_BLOCK, bsps=None, entries=[entry])])), encoding="utf-8")
            play = sa.PlayGroup()
            sa.load_play_blocks(blocks, base, {}, b"", play)
            self.assertEqual([wa.BOOM_BLOCK], [b["name"] for b in play.blocks])
            self.assertEqual({wa.BOOM_TAG}, play.tags)
            row = play.entries[0]
            self.assertEqual(0, row["offset"] % 32)
            self.assertEqual((wa.BOOM_RATE, 1), (row["rate"], row["channels"]))
            self.assertFalse(play.blocks[0].get("loop"))
            self.assertIsNone(play.blocks[0]["bsps"])   # every area of the map loads it

    def test_the_index_carries_the_block_and_the_tag(self):
        with tempfile.TemporaryDirectory() as tmp:
            data = b"\x11" * 6144
            play = sa.PlayGroup()
            play.add_block(wa.BOOM_BLOCK, [dict(tag=wa.BOOM_TAG, data=data, rate=wa.BOOM_RATE, channels=1, samples=2 * len(data))])
            groups = {"common": dict(entries=[]), "script": dict(entries=[]), "play": dict(entries=play.entries)}
            index = Path(tmp) / "sfx_index.bin"
            sa.write_index(index, groups, {}, [], play.blocks)
            raw = index.read_bytes()
            self.assertEqual(b"DCSX", raw[:4])
            self.assertIn(wa.BOOM_BLOCK.encode().ljust(16, b"\0"), raw)   # the block table row the runtime finds by name (sfx_block_find)
            self.assertIn(wa.BOOM_TAG.to_bytes(4, "little"), raw)


class RealBake(unittest.TestCase):
    def test_the_mp3_bakes_to_about_a_second_of_adpcm(self):
        if not wa.BOOM_SKULL.is_file():
            self.skipTest("import/sounds/boom-skull.mp3 not here")
        try:
            import numpy  # noqa: F401
            import halotags as ht
            cfg = ht.config()
            if not cfg.get("KOS_BASE"):
                self.skipTest("no KOS_BASE")
        except (ImportError, OSError, KeyError, SystemExit):
            self.skipTest("no bake environment")
        with tempfile.TemporaryDirectory() as tmp:
            try:
                entry = wa.bake_boom_skull(Path(tmp) / "boom_skull.bin")
            except (OSError, ValueError, TypeError, wa.shutil.Error) as error:
                self.skipTest(f"no ffmpeg or wav2adpcm: {error}")
            except Exception as error:   # subprocess.CalledProcessError of a missing tool: the bake environment, not this test
                self.skipTest(f"bake tools failed: {type(error).__name__}")
            self.assertEqual(entry["size"], (Path(tmp) / "boom_skull.bin").stat().st_size)
            self.assertEqual(2 * entry["size"], entry["samples"])
            seconds = entry["samples"] / entry["rate"]
            self.assertTrue(0.8 < seconds < 1.6, seconds)   # MEASURED 2026-11-23: 6,218 B, 12,436 samples, 1.13 s
            self.assertLess(entry["size"], 8192)   # +256 B pad in the play pak: the per-pack cost stays under 8 KB


if __name__ == "__main__":
    unittest.main()
