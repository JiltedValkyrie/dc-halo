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


def fixture():
    entries = [dict(tag=tag, offset=i * 416, size=400, samples=800, rate=8000,
                    channels=1, gain=1, pak="dialog") for i, tag in enumerate((12, 13, 14))]
    entries.append(dict(tag=15, offset=1248, size=400, samples=400, rate=8000,
                        channels=2, gain=1, pak="dialog"))
    return dict(entries=entries, loops=[dict(tag=20, name="levels\\a10\\music\\a10_01",
                tracks=[dict(start=12, loop=13, stop=14, gain=1)]),
                dict(tag=21, name="levels/a10/music/alt", tracks=[dict(start=None, loop=12, stop=None, gain=1, alt_loop=13, alt_stop=14)])])


class DialogueTests(unittest.TestCase):
    def test_index_carries_source_skip_fraction(self):
        data = fixture()
        data["entries"][0]["skip"] = 0.5
        blob = module.build_index(data, dict(dialog=1648))
        self.assertEqual(struct.unpack_from("<I", blob, 4)[0], 3)   # v3: alternate loops follow the loop table
        self.assertEqual(module.ENTRY.unpack_from(blob, 24)[-1], 32768)
        data["entries"][0]["skip"] = float("nan")
        with self.assertRaisesRegex(ValueError, "skip"):
            module.build_index(data, dict(dialog=1648))

    def test_generator_rejects_bad_ranges_and_missing_loop(self):
        data = fixture()
        with self.assertRaisesRegex(ValueError, "range"):
            module.build_index(data, dict(dialog=400))
        data["loops"][0]["tracks"][0]["stop"] = 99
        with self.assertRaisesRegex(ValueError, "missing"):
            module.build_index(data, dict(dialog=1648))

    def test_actual_runtime_lifecycle(self):
        gcc = shutil.which(os.environ.get("CC", "gcc"))
        if not gcc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory(dir=ROOT / "build") as tmp:
            tmp = Path(tmp)
            (tmp / "dialogue_index.bin").write_bytes(module.build_index(fixture(), dict(dialog=1648)))
            (tmp / "dialog.bin").write_bytes(b"\x12" * 1248 + b"\xa0\xc0" * 200)
            exe = tmp / "dialogue_test.exe"
            subprocess.run([gcc, "-std=c11", "-Wall", "-Wextra", "-Werror", str(ROOT / "tests/dialogue_test.c"),
                            str(ROOT / "src/map.c"), "-o", str(exe)], check=True)
            subprocess.run([str(exe), str(tmp)], check=True)


if __name__ == "__main__":
    unittest.main()
