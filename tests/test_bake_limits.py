"""BAKE_RESERVE_THREADS (tools/assets/bake_limits.py): the threads a bake leaves free."""
import importlib.util
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parent.parent
spec = importlib.util.spec_from_file_location("bake_limits", ROOT / "tools" / "assets" / "bake_limits.py")
bl = importlib.util.module_from_spec(spec)
spec.loader.exec_module(bl)


class Workers(unittest.TestCase):
    def setUp(self):
        patcher = mock.patch.object(bl, "configured", return_value=None)
        patcher.start()
        self.addCleanup(patcher.stop)

    def test_default_reserve(self):
        for logical, workers in ((2, 1), (4, 2), (8, 6), (32, 30), (64, 60)):
            self.assertEqual(bl.worker_threads(logical), workers, logical)

    def test_key_wins(self):
        self.assertEqual(bl.worker_threads(32, "8"), 24)
        self.assertEqual(bl.worker_threads(32, "0"), 32)

    def test_floor_one_worker(self):
        self.assertEqual(bl.worker_threads(4, "99"), 1)

    def test_bad_value_fails(self):
        for text in ("-1", "many"):
            with self.assertRaises(ValueError):
                bl.worker_threads(8, text)


class Key(unittest.TestCase):
    def test_environment_beats_file_beats_unset(self):
        with tempfile.TemporaryDirectory() as t:
            cfg = Path(t) / "config.local"
            self.assertIsNone(bl.configured({}, cfg))
            cfg.write_text("OTHER=1\nBAKE_RESERVE_THREADS= 5\n", encoding="utf-8")
            self.assertEqual(bl.configured({}, cfg), "5")
            self.assertEqual(bl.configured({bl.KEY: "7"}, cfg), "7")
            cfg.write_text("BAKE_RESERVE_THREADS=\n", encoding="utf-8")
            self.assertIsNone(bl.configured({}, cfg))


class Apply(unittest.TestCase):
    def test_child_process_sets_counts_and_priority(self):
        """A child process, so this test run keeps its own priority."""
        code = ("import sys, os; sys.path.insert(0, sys.argv[1]); import bake_limits as b; n = b.apply(); "
                "assert all(os.environ[v] == str(n) for v in b.THREAD_VARS); "
                "import ctypes; k = ctypes.windll.kernel32 if os.name == 'nt' else None; "
                "k and setattr(k.GetCurrentProcess, 'restype', ctypes.c_void_p); "
                "k and setattr(k.GetPriorityClass, 'argtypes', (ctypes.c_void_p,)); "
                "assert not k or k.GetPriorityClass(k.GetCurrentProcess()) == b.BELOW_NORMAL_PRIORITY_CLASS")
        env = {k: v for k, v in os.environ.items() if k not in bl.THREAD_VARS}
        env[bl.KEY] = "2"
        subprocess.run([sys.executable, "-c", code, str(ROOT / "tools" / "assets")], check=True, env=env, capture_output=True, timeout=60)

    def test_existing_value_stays(self):
        env = {"NUMBA_NUM_THREADS": "3"}
        with mock.patch.object(bl.os, "name", "posix"):
            bl.apply(env)
        self.assertEqual(env["NUMBA_NUM_THREADS"], "3")


class Wiring(unittest.TestCase):
    def test_entry_points_apply(self):
        for rel in ("tools/assets/build_map.py", "tools/assets/convert_bsp.py", "tools/assets/xfar.py", "tools/audio/convert_audio.py"):
            text = (ROOT / rel).read_text(encoding="utf-8")
            self.assertIn("bake_limits.apply()", text[text.rindex('if __name__ == "__main__":'):], rel)


if __name__ == "__main__":
    unittest.main()
