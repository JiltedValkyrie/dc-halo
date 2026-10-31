"""FIELD OPS VMU character record (src/vmu_char.h, docs/archive/feature/VMU_MINIGAME.md sections 1 and 5): the host test tests/vmu_char_test.c (pack, CRC-16, refusals, merge caps) and the source pins for the departure label and the record constants."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


class VmuCharRecord(unittest.TestCase):
    def test_host(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("needs a compiler")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "t.exe"
            subprocess.run([cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/vmu_char_test.c"), "-o", str(exe)], check=True)
            result = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("vmu_char_test: ok", result.stdout)

    def test_departure_label(self):
        header = read("src/vmu_char.h")
        self.assertIn("DEPARTURE", header)
        self.assertIn("not OpenCE", header)
        self.assertIn("DEPARTURE", read("tests/vmu_char_test.c"))

    def test_record_constants(self):
        header = read("src/vmu_char.h")
        self.assertIn("#define VCHR_FILE_BYTES 16", header)
        self.assertIn("#define VCHR_MAGIC 0xC1u", header)
        self.assertIn("#define VCHR_SKILLS 5", header)
        self.assertIn("#define VCHR_LEVEL_MAX 7", header)
        self.assertIn("#define VCHR_SESSIONS_PER_DAY 3", header)
        self.assertIn("#define VCHR_MERGE_LEVEL_STEP 2", header)
        self.assertIn("#define VCHR_MERGE_XP_MAX 300u", header)

    def test_profile_limit_matches_share_codec(self):
        # the 36-bit identity must be the share codec's profile count (outpost_share.h OPSH_PROFILE_VALUES)
        self.assertIn("UINT64_C(64349538048)", read("src/vmu_char.h"))
        self.assertIn("OPSH_PROFILE_VALUES UINT64_C(64349538048)", read("src/outpost_share.h"))


if __name__ == "__main__":
    unittest.main()
