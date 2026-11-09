"""Modem limits table and official pin: host build of tests/crossplay_modem_limits_test.c."""
import pathlib, shutil, subprocess, tempfile, unittest
ROOT = pathlib.Path(__file__).resolve().parents[1]

class ModemLimits(unittest.TestCase):
    @unittest.skipUnless(shutil.which("gcc"), "needs gcc")
    def test_table(self):
        with tempfile.TemporaryDirectory() as d:
            exe = pathlib.Path(d) / "t"
            subprocess.run(["gcc", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src/net"),
                            str(ROOT / "tests/crossplay_modem_limits_test.c"), str(ROOT / "src/net/crossplay_official.c"),
                            "-o", str(exe)], check=True)
            self.assertIn("PASS", subprocess.run([str(exe)], capture_output=True, text=True, timeout=30).stdout)

    def test_no_address_in_game(self):
        for name in ("crossplay_official.h", "crossplay_official.c", "crossplay_modem_limits.h", "crossplay_provider.c"):
            self.assertNotIn("192.168.", (ROOT / "src/net" / name).read_text(encoding="utf8"))
