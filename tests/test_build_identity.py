"""The tester image must not carry the build machine's identity (docs/VERSIONING.md): tools/scrub_build_identity.py replaces the KOS banner in the
ELF with a neutral same-length text and fails when an identity string is left; the Makefile disc rule runs it before mkdcdisc."""
import re
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import scrub_build_identity as sbi  # noqa: E402

BANNER = b"  someone@SomeHost:/d/Some-Workspace/dc-homebrew/KallistiOS\n  sh-elf-gcc.exe (GCC) 15.2.0\n"


def tiny_elf(body):
    """A 1-segment ELF32 (little endian) holding `body` as its only loadable data, then a debug tail."""
    ehdr = bytearray(52)
    ehdr[:4] = b"\x7fELF"
    struct.pack_into("<I", ehdr, 28, 52)                 # e_phoff
    struct.pack_into("<HH", ehdr, 42, 32, 1)             # e_phentsize, e_phnum
    phdr = struct.pack("<IIIIIIII", 1, 84, 0x8c010000, 0x8c010000, len(body), len(body), 5, 4)
    return bytes(ehdr) + phdr + body


class ScrubTests(unittest.TestCase):
    def test_the_banner_is_replaced_in_place_with_the_same_length(self):
        out, n = sbi.scrub(b"abc" + BANNER + b"def")
        self.assertEqual(n, 1)
        self.assertEqual(len(out), 6 + len(BANNER))
        self.assertIn(b"kos@build:/KallistiOS", out)
        self.assertNotIn(b"someone", out)
        self.assertNotIn(b"SomeHost", out)
        self.assertTrue(out.endswith(b"def"))
        self.assertIn(b"sh-elf-gcc.exe (GCC) 15.2.0\n", out)   # the line after it is untouched

    def test_a_clean_image_has_no_leaks_and_the_neutral_banner_is_allowed(self):
        out, _ = sbi.scrub(BANNER)
        self.assertEqual(sbi.leaks(out), [])

    def test_windows_user_paths_and_workspace_paths_are_leaks(self):
        for text in (rb"C:\Users\someone\x", b"E:/Workspace-Example/dc-homebrew/", b"/c/Workspace-Example/dc-homebrew/KallistiOS"):   # synthetic samples
            self.assertTrue(sbi.leaks(b"..." + text + b"..."), text)

    def test_the_gate_reads_the_loadable_part_only(self):
        loadable = tiny_elf(b"fine data\n")
        self.assertEqual([x for x in sbi.leaks(loadable) if not sbi._in_debug_tail(loadable, x[0])], [])
        with_tail = loadable + b"E:/Workspace-Example/dc-homebrew/KallistiOS/include"
        hits = sbi.leaks(with_tail)
        self.assertTrue(hits)
        self.assertTrue(all(sbi._in_debug_tail(with_tail, o) for o, _ in hits))   # debug strings past the program data are not on the disc
        inside = tiny_elf(b"x" + BANNER)
        self.assertTrue([x for x in sbi.leaks(inside) if not sbi._in_debug_tail(inside, x[0])])

    def test_the_makefile_runs_it_before_the_disc_tool(self):
        make = (ROOT / "Makefile").read_text(encoding="utf-8")
        rule = make[make.index("\ndisc:"):make.index("cutscene-profile-bake:", make.index("\ndisc:"))]
        self.assertLess(rule.index("scrub_build_identity.py"), rule.index("$(MKDCDISC)"))


if __name__ == "__main__":
    unittest.main()
