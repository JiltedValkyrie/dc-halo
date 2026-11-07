"""launcher/launcher_cores.py: the cores a build may use, pure functions."""
import ctypes
import os
import importlib.util
import sys
import unittest
from pathlib import Path
from unittest.mock import patch

HERE = Path(__file__).resolve().parents[1] / "launcher"
REPO = HERE.parent
spec = importlib.util.spec_from_file_location("launcher_cores", HERE / "launcher_cores.py")
lc = importlib.util.module_from_spec(spec)
spec.loader.exec_module(lc)


class FakeKernel32:
    def __init__(self, active=8, mask=0xFF, fail=False):
        self.active, self.mask, self.fail = active, mask, fail

    def GetActiveProcessorCount(self, group):
        assert group == 0xFFFF
        if self.fail:
            raise OSError("no api")
        return self.active

    def GetCurrentProcess(self):
        return -1

    def GetProcessAffinityMask(self, handle, proc, system):
        proc._obj.value = self.mask
        system._obj.value = self.mask
        return 1


class Recommend(unittest.TestCase):
    def test_table(self):
        table = {1: 1, 2: 1, 4: 3, 5: 4, 6: 4, 8: 6, 11: 9, 12: 8, 16: 12, 32: 28, 64: 60}
        for logical, want in table.items():
            self.assertEqual(lc.recommend_threads(logical), want, logical)

    def test_never_below_one(self):
        self.assertEqual(lc.recommend_threads(0), 1)
        self.assertEqual(lc.recommend_threads(-5), 1)


class ReserveAndChosen(unittest.TestCase):
    def test_round_trip(self):
        for logical in (1, 2, 6, 12, 32, 64):
            for chosen in range(1, logical + 1):
                cfg = lc.set_threads({}, chosen, logical)
                self.assertEqual(lc.chosen_threads(cfg, logical), chosen, (logical, chosen))

    def test_clamps(self):
        self.assertEqual(lc.reserve_for(32, 0), 31)      # chosen 0 -> 1 core
        self.assertEqual(lc.reserve_for(32, -3), 31)
        self.assertEqual(lc.reserve_for(32, 99), 0)      # over -> all cores
        self.assertEqual(lc.reserve_for(32, 28), 4)

    def test_saved_key_beats_the_recommendation(self):
        self.assertEqual(lc.chosen_threads({lc.RESERVE_KEY: "2"}, 32), 30)   # her reserve 2 on 32
        self.assertEqual(lc.chosen_threads({lc.RESERVE_KEY: "0"}, 8), 8)
        self.assertEqual(lc.chosen_threads({lc.RESERVE_KEY: "99"}, 8), 1)    # reserve over logical -> 1 core

    def test_unset_empty_or_bad_text_falls_back(self):
        for cfg in ({}, None, {lc.RESERVE_KEY: ""}, {lc.RESERVE_KEY: "  "}, {lc.RESERVE_KEY: "many"}, {lc.RESERVE_KEY: "-2"}):
            self.assertEqual(lc.chosen_threads(cfg, 32), 28, cfg)

    def test_set_threads_keeps_other_keys_and_the_argument(self):
        cfg = {"EMU": "flycast", "HALO_XISO": "x"}
        out = lc.set_threads(cfg, 28, 32)
        self.assertEqual(out, {"EMU": "flycast", "HALO_XISO": "x", lc.RESERVE_KEY: "4"})
        self.assertNotIn(lc.RESERVE_KEY, cfg)

    def test_kos_env_carries_the_key(self):
        spec2 = importlib.util.spec_from_file_location("image_launcher", HERE / "launcher.py")
        launcher = importlib.util.module_from_spec(spec2)
        spec2.loader.exec_module(launcher)
        env = launcher.kos_env(lc.set_threads({}, 28, 32))
        self.assertEqual(env[lc.RESERVE_KEY], "4")


class BakeCount(unittest.TestCase):
    """Parity 2026-11-06: the launcher shows min(active, affinity) cores, bake_limits.budget() counts os.cpu_count(). The reserve is written against
    bake_limits' count, so a narrow affinity mask never gives the bake more threads than the player chose."""

    def bake_limits(self):
        spec = importlib.util.spec_from_file_location("cores_bake_limits", REPO / "tools" / "assets" / "bake_limits.py")
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        return module

    def test_the_bake_gets_exactly_the_chosen_cores(self):
        bl = self.bake_limits()
        for logical, bake, chosen in ((16, 32, 12), (32, 32, 28), (6, 8, 1), (28, 28, 28)):
            reserve = lc.reserve_for(logical, chosen, bake)
            self.assertEqual(bl.budget(bake, str(reserve)), chosen, (logical, bake, chosen))
            self.assertEqual(lc.chosen_threads(lc.set_threads({}, chosen, logical, bake), logical, bake), chosen)

    def test_without_a_bake_count_it_is_the_old_rule(self):
        self.assertEqual(lc.reserve_for(32, 28), 4)
        self.assertEqual(lc.chosen_threads({lc.RESERVE_KEY: "4"}, 32), 28)

    def test_the_bake_count_is_cpu_count(self):
        self.assertEqual(lc.bake_logical_cores(cpu_count=32), 32)
        self.assertEqual(lc.bake_logical_cores(cpu_count=0), 1)
        self.assertEqual(lc.bake_logical_cores(), max(1, os.cpu_count() or 1))


class Detect(unittest.TestCase):
    def test_smaller_of_active_and_affinity(self):
        self.assertEqual(lc.detect_logical_cores(FakeKernel32(active=32, mask=0xFFFFFFF), cpu_count=99), 28)   # affinity lower
        self.assertEqual(lc.detect_logical_cores(FakeKernel32(active=6, mask=0xFFFFFFFF), cpu_count=99), 6)    # active lower
        self.assertEqual(lc.detect_logical_cores(FakeKernel32(active=16, mask=0xFFFF), cpu_count=99), 16)

    def test_api_failure_uses_cpu_count(self):
        self.assertEqual(lc.detect_logical_cores(FakeKernel32(fail=True), cpu_count=12), 12)

    def test_never_below_one(self):
        self.assertEqual(lc.detect_logical_cores(FakeKernel32(fail=True), cpu_count=0), 1)
        self.assertEqual(lc.detect_logical_cores(FakeKernel32(fail=True), cpu_count=None), max(1, __import__("os").cpu_count() or 1))
        self.assertEqual(lc.detect_logical_cores(FakeKernel32(active=0, mask=0), cpu_count=4), 4)   # an API that reports nothing

    def test_no_windll_falls_back(self):
        with patch.object(ctypes, "windll", create=True, new=None):   # attribute access on None raises AttributeError
            self.assertEqual(lc.detect_logical_cores(cpu_count=5), 5)

    def test_over_64_returns_the_real_count(self):
        self.assertEqual(lc.detect_logical_cores(FakeKernel32(active=96, mask=0xFFFFFFFFFFFFFFFF), cpu_count=96), 96)
        self.assertEqual(lc.detect_logical_cores(FakeKernel32(active=128, mask=0xFF), cpu_count=64), 128)
        self.assertEqual(lc.detect_logical_cores(FakeKernel32(active=64, mask=0xFFFFFFFFFFFFFFFF), cpu_count=64), 64)


class Range(unittest.TestCase):
    def test_up_to_64_has_no_note(self):
        self.assertEqual(lc.budget_range(32), ((1, 32), ""))
        self.assertEqual(lc.budget_range(64), ((1, 64), ""))

    def test_over_64_caps_and_says_so(self):
        (low, high), note = lc.budget_range(96)
        self.assertEqual((low, high), (1, 64))
        self.assertIn("96", note)
        self.assertIn("64", note)

    def test_one_core(self):
        self.assertEqual(lc.budget_range(1), ((1, 1), ""))


class LastBuild(unittest.TestCase):
    def test_format(self):
        cases = {(0, 1): "0 s, 1 core", (59, 4): "59 s, 4 cores", (60, 2): "1 min, 2 cores", (2700, 28): "45 min, 28 cores",
                 (3660, 8): "1 h 1 min, 8 cores", (5520, 28): "1 h 32 min, 28 cores", (7200, 8): "2 h, 8 cores"}
        for (seconds, cores), want in cases.items():
            self.assertEqual(lc.format_last_build(seconds, cores), want, (seconds, cores))

    def test_61_and_92_minutes(self):
        self.assertEqual(lc.format_last_build(61 * 60, 2), "1 h 1 min, 2 cores")
        self.assertEqual(lc.format_last_build(92 * 60, 1), "1 h 32 min, 1 core")

    def test_hidden_before_the_first_build(self):
        self.assertIsNone(lc.last_build_text({}))
        self.assertIsNone(lc.last_build_text({lc.LAST_SECONDS_KEY: "100"}))
        self.assertIsNone(lc.last_build_text({lc.LAST_CORES_KEY: "8"}))
        self.assertIsNone(lc.last_build_text({lc.LAST_SECONDS_KEY: "x", lc.LAST_CORES_KEY: "8"}))

    def test_only_a_successful_build_records(self):
        cfg = {"EMU": "flycast"}
        self.assertEqual(lc.record_last_build(cfg, 5520, 28, ok=False), cfg)
        done = lc.record_last_build(cfg, 5520, 28)
        self.assertEqual(done, {"EMU": "flycast", lc.LAST_SECONDS_KEY: "5520", lc.LAST_CORES_KEY: "28"})
        self.assertEqual(lc.last_build_text(done), "1 h 32 min, 28 cores")
        self.assertNotIn(lc.LAST_SECONDS_KEY, cfg)

    def test_a_failed_build_keeps_the_old_record(self):
        old = lc.record_last_build({}, 600, 4)
        self.assertEqual(lc.record_last_build(old, 99999, 32, ok=False), old)


if __name__ == "__main__":
    unittest.main()
