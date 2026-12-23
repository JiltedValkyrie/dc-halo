"""A GD-ROM mounts from its high-density area (src/gdrom_toc.c); a CD-R mounts as before."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
KOS = ROOT / "third_party/KallistiOS/kernel/arch/dreamcast"
CC = shutil.which(os.environ.get("CC", "gcc"))


class GdromToc(unittest.TestCase):
    @unittest.skipIf(not CC or not KOS.is_dir(), "host gcc or KallistiOS unavailable")
    def test_the_data_track_of_each_disc_type(self):
        source = (KOS / "hardware/cdrom.c").read_text(encoding="utf-8")
        locate = re.search(r"^uint32_t cdrom_locate_data_track\(.*?^}", source, re.M | re.S)
        with tempfile.TemporaryDirectory() as tmp:
            cut = Path(tmp) / "locate.h"
            cut.write_text(locate.group(0) + "\n", encoding="utf-8")
            exe = Path(tmp) / "t"
            subprocess.run([CC, "-std=gnu17", "-Wall", "-Wextra", "-Werror", "-Isrc", "-Itests/fixtures/gdrom_toc",
                            f'-DKOS_LOCATE="{cut.as_posix()}"', "tests/gdrom_toc_test.c", "-o", str(exe)],
                           check=True, cwd=ROOT)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual((run.returncode, run.stdout.strip()), (0, "gdrom_toc ok"), run.stderr)

    def test_both_programs_link_the_wrap(self):
        self.assertIn("--wrap=cdrom_read_toc", (ROOT / "Makefile").read_text(encoding="utf-8"))
        self.assertIn("--wrap=cdrom_read_toc", (ROOT / "mk/mp.mk").read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()
