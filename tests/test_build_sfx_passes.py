"""F-BUILD-SFX-PASSES: build_map.build reruns the audio steps when sfx_areas.py exits 2 (an sfx quality re-encode), up to SFX_REENCODE_PASSES runs of sfx. c40 needed two
re-encodes on 11-07 (the plan moved 4 -> 6 steps between the passes); one pass lost a 905 s bake window. Stubbed steps, no real conversion."""
import subprocess
import sys
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tools" / "audio"))
import build_map  # noqa: E402


def fake_build(sfx_exit_codes):
    """build() over a two step table; sfx exits with the codes in order (0 after the list). Returns the steps run, in order."""
    ran, codes = [], list(sfx_exit_codes)

    def run(command, env=None):
        ran.append(command[0])
        if command[0] == "sfx" and codes:
            code = codes.pop(0)
            if code:
                raise subprocess.CalledProcessError(code, command)

    table = {"audio": ["audio"], "campaign": ["campaign"], "sfx": ["sfx"]}
    with mock.patch.object(build_map, "steps", return_value=table), mock.patch.object(build_map, "check_cs_patch"), \
            mock.patch.object(build_map, "run", side_effect=run), mock.patch.object(build_map, "record_bake"), mock.patch("builtins.print"):
        build_map.build("zz_test_map")
    return ran


class SfxPasses(unittest.TestCase):
    def test_three_runs_of_sfx(self):
        self.assertEqual(build_map.SFX_REENCODE_PASSES, 3)

    def test_one_re_encode(self):
        self.assertEqual(fake_build([2]), ["audio", "campaign", "sfx", "audio", "sfx"])   # campaign reads clip lengths: not rerun

    def test_two_re_encodes_converge(self):   # c40 11-07
        self.assertEqual(fake_build([2, 2]), ["audio", "campaign", "sfx", "audio", "sfx", "audio", "sfx"])

    def test_a_third_ask_stops_the_build(self):
        with self.assertRaises(subprocess.CalledProcessError) as caught:
            fake_build([2, 2, 2])
        self.assertEqual(caught.exception.returncode, 2)

    def test_other_failures_are_not_retried(self):
        with self.assertRaises(subprocess.CalledProcessError) as caught:
            fake_build([1])
        self.assertEqual(caught.exception.returncode, 1)
        with self.assertRaises(subprocess.CalledProcessError):
            fake_build([2, 1])   # a real error inside a re-encode pass


if __name__ == "__main__":
    unittest.main()
