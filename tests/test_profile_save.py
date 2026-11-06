"""GitHub #23 / #33: the permanent PROFILE (src/profile_save.h, HALOPROF + HALOPRF2), host tests and the source pins that keep the single write, the lock and the labels."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


def read(path):
    return (ROOT / path).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


HEADER = read("src/profile_save.h")


def function(text, signature):
    start = text.index(signature)
    return text[start:text.index("\n}\n", start)]


class ProfileHost(unittest.TestCase):
    def run_c(self, flags):
        if not CC:
            self.skipTest("SKIPPED, NOT RUN: needs a host C compiler (gcc / CC) and there is none")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "profile_save_test.exe"
            subprocess.run([CC, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", *flags, "-I", str(ROOT / "src"), str(ROOT / "tests/profile_save_test.c"), "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("profile_save: 0 failures", run.stdout)

    def test_profile(self):
        self.run_c([])

    def test_profile_dreamcast_math(self):
        self.run_c(["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"])


class ProfileSource(unittest.TestCase):
    def test_one_function_clears_the_lock(self):
        self.assertEqual(1, len(re.findall(r"write_pending = 0", HEADER)))   # no code path clears it but the write
        write = function(HEADER, "static inline int prf_write(")
        self.assertIn("s->write_pending = 0;", write)
        self.assertEqual(0, len(re.findall(r"write_pending = 0", HEADER.replace(write, ""))))
        # the lock is cleared on every outcome: the clear is not inside the success branch
        self.assertLess(write.index("} else if (s->fails < 255) s->fails++;"), write.index("s->write_pending = 0;"))

    def test_labels_and_files(self):
        self.assertIn("DEPARTURE", HEADER)
        for needle in ('#define PRF_FILE_A "HALOPROF"', '#define PRF_FILE_B "HALOPRF2"', "#define PRF_FILE_BYTES (PRF_HEADER_BYTES + PRF_BODY_MAX)", "#define PRF_SKULLS 7"):
            self.assertIn(needle, HEADER)
        for other in ("HALOSAV", "HALOCFG"):
            self.assertNotIn('"' + other + '"', HEADER)   # named in comments only, never a file this header touches

    def test_crc_scope(self):
        crc = function(HEADER, "static inline uint32_t prf_file_crc(")
        self.assertIn("prf_crc_run(c, d + 4, 4)", crc)       # version | pad | used
        self.assertIn("prf_crc_run(c, d + 12, 4)", crc)      # generation
        self.assertIn("prf_crc_run(c, d + PRF_HEADER_BYTES, used)", crc)

    def test_only_a_non_newest_file_is_the_target(self):
        self.assertIn("return s->newest_slot == 0u ? 1 : 0;", HEADER)

    def test_mutators_check_the_gate_and_the_cheat_flag(self):
        for name in ("prf_unlock", "prf_find", "prf_finish", "prf_select"):
            self.assertIn("!prf_open(s, allowed)", function(HEADER, f"static inline int {name}("), name)
        self.assertIn("return allowed && !s->debug_cheating;", HEADER)


if __name__ == "__main__":
    unittest.main()
