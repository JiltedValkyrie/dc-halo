"""Dead sfx files stay off the disc (docs/archive/campaign/DISC_LOAD_PLAN.md D6): build_map.disc_sfx_files drops weapon_audio.py's charge loop (copied
into sfx_play.bin, never opened on the Dreamcast) and empty group paks (no index entry, src/sfx.c group_stream never opens them), and refuses
an empty pak that still has an index entry."""
import re
import struct
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import build_map  # noqa: E402


def index(groups, rows):
    """sfx_areas.write_index layout, enough for the group table and the entries (group = row[6])."""
    out = bytearray(b"DCSX" + struct.pack("<6I", 2, len(groups), len(rows), 0, 0, 0))
    for g in groups:
        out += g.encode().ljust(24, b"\0")
    for tag, group in rows:
        out += struct.pack("<IIIIHBBHH", tag, 0, 32, 16, 22050, 1, group, 0, 0)
    return bytes(out + struct.pack("<I", 0))


class DiscSfxFilesTests(unittest.TestCase):
    def build(self, groups, rows, sizes):
        d = Path(tempfile.mkdtemp()) / "sfx"
        d.mkdir()
        (d / "sfx_index.bin").write_bytes(index(groups, rows))
        for name, size in sizes.items():
            (d / name).write_bytes(b"\1" * size)
        return d

    def test_drops_charge_loop_and_empty_groups(self):
        d = self.build(["common", "script", "a10a", "play"], [(1, 0), (2, 3)],
                       {"sfx_common.bin": 64, "sfx_script.bin": 0, "sfx_a10a.bin": 0, "sfx_play.bin": 64, "weapon_charge.bin": 100,
                        "aivox.bin": 8, "matfx.bin": 8})
        kept = [f.name for f in build_map.disc_sfx_files(d)]
        self.assertEqual(kept, ["aivox.bin", "matfx.bin", "sfx_common.bin", "sfx_index.bin", "sfx_play.bin"])

    def test_empty_group_with_an_entry_is_refused(self):
        d = self.build(["common", "script"], [(1, 0), (7, 1)], {"sfx_common.bin": 64, "sfx_script.bin": 0})
        with self.assertRaisesRegex(ValueError, "sfx_script.bin is empty but sound tag 7"):
            build_map.disc_sfx_files(d)

    def test_runtime_never_opens_what_is_dropped(self):
        for path in (ROOT / "src").glob("*.[ch]"):
            for name in build_map.SFX_PC_ONLY:
                self.assertNotIn(name, path.read_text(encoding="utf-8"), path.name)
        sfx = (ROOT / "src" / "sfx.c").read_text(encoding="utf-8")
        opens = re.findall(r"fopen\(", sfx)
        self.assertEqual(len(opens), 3)   # the index (disc_fopen in a match, fopen in the campaign) and group_stream: a group pak is opened only through an entry's or a block's group
        self.assertIn('"%s/sfx/sfx_%s.bin", map_root(), group_names[group]', sfx)

    def test_both_stagers_use_it(self):
        self.assertIn('for f in disc_sfx_files(src / "sfx"):', (ROOT / "tools/assets/build_map.py").read_text(encoding="utf-8"))
        a10 = (ROOT / "tools/assets/build_map.py").read_text(encoding="utf-8")
        a10 = a10[a10.index("def audio_dependencies("):a10.index("def main(")]   # a10's checks and its staging (stage_a10_disc)
        self.assertIn('for f in disc_sfx_files(a / "sfx"):', a10)
        self.assertNotIn('(staged / f"sfx/sfx_{name}.bin").stat().st_size)', a10)   # audio_dependencies: an absent empty pak is size 0


if __name__ == "__main__":
    unittest.main()
