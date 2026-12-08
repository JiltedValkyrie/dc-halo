"""#391 R2: a save of another build of a map resumes when the tables match and every live track's code is unchanged; tests/campaign_resume_test.c runs the real campaign.c."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class ResumeTests(unittest.TestCase):
    def test_resume_across_builds_over_the_real_campaign_c(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "resume.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Dmemalign(a,n)=malloc(n)", "-I", str(ROOT / "src"),
                            "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/campaign_resume_test.c"), str(ROOT / "src/campaign.c"),
                            "-lm", "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True, cwd=tmp, env={**os.environ, "TEMP": tmp})
        self.assertEqual(0, run.returncode, run.stdout + run.stderr)
        self.assertTrue(run.stdout.rstrip().endswith("ok"), run.stdout)

    def test_level_writes_and_reads_the_resume_rows(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertIn("campaign_resume_prepare(&campaign,script,&s->resume);", level)
        self.assertIn('printf("SAVE RESUMED: package %08lx', level)


if __name__ == "__main__":
    unittest.main()
