import importlib.util
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("build_dialogue", ROOT / "tools/assets/build_dialogue.py")
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)


# OpenCE snd! mouth data of the fixture's permutations (30 Hz bytes); tag 13 and the rest have none (tests/dialogue_test.c reads tag 12's)
MOUTHS = {(12, "0"): bytes([0, 204])}


def fixture():
    entries = [dict(tag=tag, perm="0", offset=i * 416, size=400, samples=800, rate=8000,
                    channels=1, gain=1, pak="dialog") for i, tag in enumerate((12, 13, 14))]
    entries.append(dict(tag=15, perm="0", offset=1248, size=400, samples=400, rate=8000,
                        channels=2, gain=1, pak="dialog"))
    return dict(entries=entries, loops=[dict(tag=20, name="levels\\a10\\music\\a10_01",
                tracks=[dict(start=12, loop=13, stop=14, gain=1)]),
                dict(tag=21, name="levels/a10/music/alt", tracks=[dict(start=None, loop=12, stop=None, gain=1, alt_loop=13, alt_stop=14)]),
                # lsnd flag bit 1 "not a loop": the loop sound plays once (a10_cryoexit_foley has no start, the combat stingers may)
                dict(tag=22, name="once/with_start", flags=2, tracks=[dict(start=12, loop=13, stop=None, gain=1)]),
                dict(tag=23, name="once/no_start", flags=2, tracks=[dict(start=None, loop=14, stop=None, gain=1)])])


class DialogueTests(unittest.TestCase):
    def test_index_carries_source_skip_fraction(self):
        data = fixture()
        data["entries"][0]["skip"] = 0.5
        blob = module.build_index(data, dict(dialog=1648), MOUTHS)
        self.assertEqual(struct.unpack_from("<I", blob, 4)[0], 4)   # v4: alternate loops follow the loop table, the mouth curves the alternates
        self.assertEqual(module.ENTRY.unpack_from(blob, 24)[8], 32768)
        data["entries"][0]["skip"] = float("nan")
        with self.assertRaisesRegex(ValueError, "skip"):
            module.build_index(data, dict(dialog=1648), MOUTHS)

    def test_not_a_loop_flag_reaches_the_loop_record(self):
        blob = module.build_index(fixture(), dict(dialog=1648), MOUTHS)
        _, _, entries, loops, entry_size, _ = struct.unpack_from("<4s5I", blob)
        rows = {r[0]: r for r in (module.LOOP.unpack_from(blob, 24 + entry_size * entries + 24 * i) for i in range(loops))}
        self.assertEqual([rows[t][5] for t in (20, 21, 22, 23)], [0, 0, 1, 1])   # reserved = once

    def test_mouth_curves_follow_the_alternates_and_each_entry_points_at_its_own(self):
        blob = module.build_index(fixture(), dict(dialog=1648), MOUTHS)
        _, _, entries, loops, entry_size, loop_size = struct.unpack_from("<4s5I", blob)
        self.assertEqual((entry_size, loop_size), (32, 24))
        tail = 24 + entry_size * entries + loop_size * loops + 8 * loops
        self.assertEqual(blob[tail:], bytes([0, 204]))
        rows = {r[0]: r for r in (module.ENTRY.unpack_from(blob, 24 + entry_size * i) for i in range(entries))}
        self.assertEqual((rows[12][9], rows[12][10]), (0, 2))
        self.assertEqual(rows[13][10], 0)   # no curve: no mouth movement

    def test_curves_are_bounded_and_missing_ones_are_empty(self):
        with self.assertRaisesRegex(ValueError, "mouth"):
            module.build_index(fixture(), dict(dialog=1648), {(12, "0"): bytes(8193)})
        blob = module.build_index(fixture(), dict(dialog=1648), {})
        _, _, entries, loops, entry_size, loop_size = struct.unpack_from("<4s5I", blob)
        self.assertEqual(len(blob), 24 + entry_size * entries + loop_size * loops + 8 * loops)

    def test_generator_rejects_bad_ranges_and_missing_loop(self):
        data = fixture()
        with self.assertRaisesRegex(ValueError, "range"):
            module.build_index(data, dict(dialog=400), MOUTHS)
        data["loops"][0]["tracks"][0]["stop"] = 99
        with self.assertRaisesRegex(ValueError, "missing"):
            module.build_index(data, dict(dialog=1648), MOUTHS)

    def test_actual_runtime_lifecycle(self):
        gcc = shutil.which(os.environ.get("CC", "gcc"))
        if not gcc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory(dir=ROOT / "build") as tmp:
            tmp = Path(tmp)
            (tmp / "dialogue_index.bin").write_bytes(module.build_index(fixture(), dict(dialog=1648), MOUTHS))
            (tmp / "dialog.bin").write_bytes(b"\x12" * 1248 + b"\xa0\xc0" * 200)
            exe = tmp / "dialogue_test.exe"
            subprocess.run([gcc, "-std=c11", "-Wall", "-Wextra", "-Werror", str(ROOT / "tests/dialogue_test.c"),
                            str(ROOT / "src/map.c"), "-o", str(exe)], check=True)
            subprocess.run([str(exe), str(tmp)], check=True)


if __name__ == "__main__":
    unittest.main()
