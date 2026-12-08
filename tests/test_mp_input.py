"""Guest controls through production send/receive; transport is a copied datagram."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path
from tests.test_mp_guest import function

ROOT = Path(__file__).resolve().parents[1]


class GuestInput(unittest.TestCase):
    def test_production_stream(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        self.assertIsNotNone(cc)
        version = subprocess.check_output([cc, "--version"], text=True).lower()
        sh4zam = Path(os.environ.get("SH4ZAM", ROOT / "third_party/SH4DER-PVR/third_party/sh4zam")) / "include"
        self.assertTrue((sh4zam / "sh4zam/shz_sh4zam.h").is_file())
        text = (ROOT / "src/level.c").read_text(encoding="utf-8")
        start = text.index("/* Host: one per guest, slot p is remote[p - 1].")
        generated = text[start:text.index("} mp_online_t;", start) + len("} mp_online_t;")]
        generated += '''
typedef struct {mp_match_t match;mp_online_t online;uint8_t ready;} mp_run_t;
static mp_run_t *mp_run;
'''
        begin = text.index("/* The guest's row on this host;")
        generated += text[begin:text.index('#include "vmu_leaderboard.h"', begin)]
        generated += '''
'''
        for signature in ("static int mp_level_guest(", "static void mp_level_input_send(", "static void mp_level_receive("):
            generated += function(text, signature)
        with tempfile.TemporaryDirectory(prefix="mp-input-") as temp:
            directory = Path(temp)
            (directory / "mp_input_generated.h").write_text(generated, encoding="utf-8")
            for fast in (False, True):
                flags = ["-ffast-math"] if fast else []
                if fast and ("clang" in version or "zig" in version):
                    flags += ["-Wno-nan-infinity-disabled"]
                exe = directory / f"input-{int(fast)}.exe"
                build = subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", *flags,
                    "-DDCE_MULTIPLAYER=1", "-Isrc", f"-I{directory}", f"-I{sh4zam}",
                    "tests/mp_input_test.c", "src/net/mp_net_vehicles.c", "-lm", "-o", str(exe)], cwd=ROOT, capture_output=True, text=True)
                self.assertEqual(build.returncode, 0, build.stdout + build.stderr)
                run = subprocess.run([str(exe)], cwd=ROOT, capture_output=True, text=True)
                self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
                self.assertIn("PASS guest input:", run.stdout)
                print(f"fast={int(fast)}: {run.stdout.strip()}")

    def test_frame_and_life_boundaries(self):
        text = (ROOT / "src/level.c").read_text(encoding="utf-8")
        frame = text[text.index("if(mp_mode) {   /* MULTIPLAYER: the match's ticks"):]
        self.assertLess(frame.index("mp_level_tick()"), frame.index("mp_level_input_send(&co,"))
        self.assertIn("controller_missing || mp_pause_open || mp_pause_was_open || player_input_off", frame)
        self.assertIn("controller_missing && mp_mode != 2", text)
        self.assertIn("!controller_missing || mp_mode == 2", text)
        self.assertIn("net_input_host_reset(&o->input)", function(text, "static int mp_level_bot_spawn("))
        self.assertIn("mp_input_reset(&r->online.outgoing)", text)
        self.assertNotIn("network player simulation is not connected", text)


if __name__ == "__main__":
    unittest.main()
