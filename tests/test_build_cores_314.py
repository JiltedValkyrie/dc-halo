"""The launcher's Cores number is the most logical cores the whole build uses (#314: "I set it to 28 cores and it used all 32").
Only the bake tools pinned themselves (bake_limits.apply); now the launcher process and build-game.ps1 are pinned before the first step, so every child inherits the mask."""
import sys
import types
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "launcher"))
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import launcher   # noqa: E402
import launcher_cores   # noqa: E402
import bake_limits   # noqa: E402


def fake_limits(n, pinned):
    return types.SimpleNamespace(budget=lambda reserve=None: n, leave_cores_free=lambda: pinned.append(n))


class Cap(unittest.TestCase):
    def test_28_of_32_is_a_budget_of_28(self):
        reserve = launcher_cores.reserve_for(32, 28, 32)
        self.assertEqual(4, reserve)
        self.assertEqual(28, bake_limits.budget(32, str(reserve)))

    def test_launcher_pins_itself_before_the_python_setup(self):
        order, pinned = [], []
        with patch.object(launcher, "ensure_fresh_deps", side_effect=lambda *a: order.append("deps")), \
                patch.object(launcher, "bake_limits", return_value=fake_limits(28, pinned)), \
                patch.object(launcher, "build_env_ready", side_effect=lambda: order.append("python") or True), \
                patch.object(launcher, "missing_build_deps", return_value=[]):
            launcher.prepare_build_env({}, lambda q: "n", lambda t: order.append("say"))
        self.assertEqual([28], pinned)
        self.assertLess(order.index("deps"), order.index("python"))

    def test_library_pools_never_above_the_cores_number(self):
        with patch.object(launcher, "bake_limits", return_value=fake_limits(28, [])), patch.dict(launcher.os.environ, {"NUMBA_NUM_THREADS": "64", "OMP_NUM_THREADS": "8"}):
            launcher.os.environ.pop("OPENBLAS_NUM_THREADS", None)   # unset here: a caller's own cap (the launcher's suite run sets 2) is not this test's input; patch.dict puts it back
            env = launcher.kos_env({})
        self.assertEqual(("28", "8", "28"), (env["NUMBA_NUM_THREADS"], env["OMP_NUM_THREADS"], env["OPENBLAS_NUM_THREADS"]))

    def test_the_real_pin_is_bake_limits_leave_cores_free(self):
        src = (ROOT / "launcher" / "launcher.py").read_text(encoding="utf-8")
        body = src[src.index("def cap_cores("):src.index("def kos_env(")]
        self.assertIn("limits.leave_cores_free()", body)
        self.assertIn("SetProcessAffinityMask(k32.GetCurrentProcess(), (1 << keep) - 1)", (ROOT / "tools" / "assets" / "bake_limits.py").read_text(encoding="utf-8"))


class BuildGame(unittest.TestCase):
    def setUp(self):
        self.ps = (ROOT / "tools" / "build-game.ps1").read_text(encoding="utf-8")

    def test_pinned_before_the_first_child_step(self):
        at = self.ps.index("[System.Diagnostics.Process]::GetCurrentProcess().ProcessorAffinity = ")
        self.assertLess(at, self.ps.index("& $py $h2prep --prepare-map"))
        self.assertLess(at, self.ps.index("& $bash -lc \"bash '$script'"))   # make and the compilers inherit it
        self.assertLess(self.ps.index('$capText = (& $py (Join-Path $root "tools\\assets\\bake_limits.py") budget)'), at)

    def test_mask_is_exact_bits_not_a_float(self):
        self.assertIn("[IntPtr][long]((([uint64]1) -shl $cap) - 1)", self.ps)
        self.assertNotIn("Math]::Pow", self.ps)

    def test_library_pools_are_capped_too(self):
        line = next(l for l in self.ps.splitlines() if 'foreach ($v in "NUMBA_NUM_THREADS", "OMP_NUM_THREADS", "OPENBLAS_NUM_THREADS")' in l)
        self.assertIn('-gt $cap', line)


class Label(unittest.TestCase):
    def test_the_label_says_what_the_number_means(self):
        gui = (ROOT / "launcher" / "gui_tk.py").read_text(encoding="utf-8")
        self.assertIn('f"Build uses {m[\'use\']} of {m[\'of\']} cores"', gui)


if __name__ == "__main__":
    unittest.main()
