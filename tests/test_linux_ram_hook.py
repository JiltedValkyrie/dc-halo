"""linux/pylib/sitecustomize.py: the RAM size for tools/assets/bake_ram.py in the Linux build container."""
import importlib.util
import os
import subprocess
import sys
import tempfile
import types
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
PYLIB = ROOT / "linux" / "pylib"
SAMPLE = "MemTotal:       32768000 kB\nMemFree:         1024000 kB\nMemAvailable:   20480000 kB\nHugePages_Total:       0\n"


def load_hook(os_name):
    """The hook module as started on os_name, and the import finders it added."""
    spec = importlib.util.spec_from_file_location("linux_ram_hook", PYLIB / "sitecustomize.py")
    hook = importlib.util.module_from_spec(spec)
    finders = []
    with mock.patch.object(sys, "meta_path", finders), mock.patch.object(os, "name", os_name):
        spec.loader.exec_module(hook)
    return hook, finders


class LinuxRamHook(unittest.TestCase):
    def setUp(self):
        self.hook, self.finders = load_hook("posix")
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.meminfo = Path(folder.name) / "meminfo"

    def test_reads_total_and_available(self):
        self.meminfo.write_text(SAMPLE, encoding="ascii")
        self.assertEqual(self.hook.meminfo_mb(self.meminfo), (32000, 20000))

    def test_unreadable_keeps_the_fallback(self):
        module = types.SimpleNamespace(ram_mb=lambda: (8192, 3072))
        self.hook.patch(module, self.meminfo)
        self.assertEqual(module.ram_mb(), (8192, 3072))
        self.meminfo.write_text("MemTotal: 1 kB\n", encoding="ascii")
        self.assertEqual(module.ram_mb(), (8192, 3072))

    def test_installs_only_off_windows(self):
        self.assertEqual(self.finders, [self.hook.Finder])
        self.assertEqual(load_hook("nt")[1], [])

    def test_the_script_sets_the_path(self):
        script = (ROOT / "linux" / "dc-halo.sh").read_text(encoding="utf-8")
        self.assertIn('-e "PYTHONPATH=$ROOT/linux/pylib"', script)

    @unittest.skipUnless(os.path.exists("/proc/meminfo"), "needs /proc/meminfo")
    def test_real_import_gets_the_real_ram(self):
        code = "import bake_ram, sitecustomize as s; print(bake_ram.ram_mb()[0] == s.meminfo_mb()[0])"
        env = dict(os.environ, PYTHONPATH=os.pathsep.join([str(PYLIB), str(ROOT / "tools" / "assets")]))
        out = subprocess.run([sys.executable, "-c", code], env=env, capture_output=True, text=True, check=True)
        self.assertEqual(out.stdout.strip(), "True")


if __name__ == "__main__":
    unittest.main()
