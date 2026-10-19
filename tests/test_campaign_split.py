"""Vehicles spec phase P-A2 gate: the compiler split must not move a byte of the a10 package.

Golden set: `a10.dccp`, `objects.bin`, `ai.bin`, `cameras.bin`, `runtime_audit.json` written by the UNCHANGED converter at the start of P-A2.
`A10_GOLDEN=<dir>` names the directory that holds them; the test SKIPS (never passes) when it is unset, so a green run without it proves
nothing about the gate. Regenerate a golden only on purpose (P-A3 changes the bytes by design and carries its own gate).

The compile runs in memory (`package(..., dry_run=True, report=...)`): no file under assets_build is touched.
"""
import hashlib
import os
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import campaign_maps
import convert_campaign as cc

FILES = ("a10.dccp", "objects.bin", "ai.bin", "cameras.bin", "runtime_audit.json")
A10 = ROOT / "assets_build/a10"


def sha(name, data):
    if name.endswith(".json"):
        data = data.replace(b"\r\n", b"\n")   # the converter writes text mode: CRLF on Windows
    return hashlib.sha256(data).hexdigest()


class A10GoldenTests(unittest.TestCase):
    def test_a10_package_is_byte_identical_to_the_golden(self):
        golden = os.environ.get("A10_GOLDEN")
        if not golden:
            self.skipTest("A10_GOLDEN is unset: this gate proves nothing without a golden directory")
        golden = Path(golden)
        if not (A10 / "campaign/scripts.json").exists():
            self.skipTest("local scenario not extracted")
        import cutscene_profiles as cp
        report = {}
        cc.package(A10, cp.load_selected_build_profile(A10), dry_run=True, report=report)   # the profile main() passes (read-only)
        for name in FILES:
            self.assertEqual(sha(name, (golden / name).read_bytes()), sha(name, report["files"][name]), name)


class A10StaysStrictTests(unittest.TestCase):
    """Facts that hold without a golden: a10 is the strict, playable, flagged map and its names are still exported."""

    def test_module_contract(self):
        a10 = campaign_maps.load("a10")
        self.assertTrue(a10.STRICT and a10.PLAYABLE)
        self.assertEqual(cc.FLAG_A10_STAGES, a10.FLAGS)
        self.assertEqual((43, 7), (len(a10.THREADS), len(a10.bsp_names(None, None))))
        self.assertIs(cc.THREADS, a10.THREADS)
        self.assertIs(cc.CHEAT_BSP, a10.CHEAT_BSP)
        self.assertEqual(1, a10.point_bsp("chief_basea10"))
        self.assertEqual(6, a10.point_bsp("cheat_final_flag"))
        self.assertIsNone(a10.point_bsp("anything_else"))

    def test_a_strict_package_has_no_skip_keys(self):
        if not (A10 / "campaign/scripts.json").exists():
            self.skipTest("local scenario not extracted")
        report = {}
        cc.package(A10, None, dry_run=True, report=report)
        self.assertFalse({"skipped", "gated_waits", "unresolved_spawns"} & set(report["audit"]))

    def test_dry_run_writes_nothing(self):
        directory = A10 / "campaign"
        if not (directory / "scripts.json").exists():
            self.skipTest("local scenario not extracted")
        before = {p.name: p.stat().st_mtime_ns for p in directory.iterdir()}
        cc.package(A10, None, dry_run=True)
        self.assertEqual(before, {p.name: p.stat().st_mtime_ns for p in directory.iterdir()})


if __name__ == "__main__":
    unittest.main()
