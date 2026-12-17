"""Execute the production match snapshot sender/receiver with a mock transport.

Real wire codecs, slot mapping and weapon/gameplay structures; no image/runtime
or guest lifecycle/prediction acceptance is implied by this native fixture.
"""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def function(text, name):
    start = text.index(f"static void {name}(")
    # Some functions also have forward declarations near the frame loop.
    while text.index(";", start) < text.index("{", start):
        start = text.index(f"static void {name}(", start + 1)
    return text[start:text.index("\n}\n", start) + 3]


class MatchSnapshot(unittest.TestCase):
    def test_production_stream_and_atomic_inbox(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        self.assertIsNotNone(cc)
        version = subprocess.check_output([cc, "--version"], text=True).lower()
        sh4zam = Path(os.environ.get("SH4ZAM", ROOT / "third_party/SH4DER-PVR/third_party/sh4zam")) / "include"
        self.assertTrue((sh4zam / "sh4zam/shz_sh4zam.h").is_file())
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        begin = level.index("/* Host: one per guest, slot p is remote[p - 1].")
        online = level[begin:level.index("} mp_online_t;", begin) + len("} mp_online_t;")]
        begin = level.index("/* The guest's row on this host;")
        helpers = level[begin:level.index('#include "vmu_leaderboard.h"', begin)]
        functions = "static unsigned mp_level_vehicles_put(mp_run_t *r, const mp_remote_t *o, unsigned g, uint8_t *out, uint32_t tick) { (void)r; (void)o; (void)g; (void)out; (void)tick; return 0; }\n"
        functions += "\n".join(function(level, name) for name in (
            "mp_level_receive", "mp_level_poll", "mp_level_snapshot_players",
            "mp_level_snapshot_authority", "mp_level_snapshot_more",
            "mp_level_snapshot_send"))
        generated = online + """
_Static_assert(sizeof(mp_online_t)<=sizeof(mp_nav_work_t),"a network match costs less than the bots' A* work");
typedef struct {uint8_t held;} mp_bot_trigger_t;
typedef struct {mp_match_t match;mp_online_t online;float pitch[7];uint8_t ready,gren[7];uint16_t end_ticks;gthrow_t gthrow[7];mp_bot_trigger_t trig[7];float bot_camo[7];uint16_t bot_camo_ticks[7];} mp_run_t;
static mp_run_t *mp_run;
""" + helpers + functions
        with tempfile.TemporaryDirectory(prefix="mp-snapshot-") as temp:
            directory = Path(temp)
            (directory / "mp_snapshot_generated.h").write_text(generated, encoding="utf-8")
            for fast in (False, True):
                exe = directory / f"snapshot-{int(fast)}.exe"
                flags = ["-ffast-math"] if fast else []
                if fast and ("clang" in version or "zig" in version):
                    flags += ["-Wno-nan-infinity-disabled"]
                build = subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", *flags,
                    "-DDCE_MULTIPLAYER=1", "-Isrc", f"-I{directory}", f"-I{sh4zam}",
                    "tests/mp_snapshot_test.c", "src/net/mp_net_vehicles.c", "-lm", "-o", str(exe)],
                    cwd=ROOT, capture_output=True, text=True)
                self.assertEqual(build.returncode, 0, build.stdout + build.stderr)
                run = subprocess.run([str(exe)], cwd=ROOT, capture_output=True, text=True)
                self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
                self.assertIn("PASS match snapshots:", run.stdout)
                print(f"fast={int(fast)}: {run.stdout.strip()}")

    def test_frame_placement_and_lifecycle_hold(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        frame = level[level.index("if(mp_mode) {   /* MULTIPLAYER: the match's ticks"):]
        self.assertLess(frame.index("mp_level_tick()"), frame.index("mp_level_snapshot_send(&co)"))
        step = function(level, "mp_level_step")
        self.assertNotIn("mp_level_snapshot_send", step)  # never per catch-up step
        self.assertNotIn("network player simulation is not connected", level)
        receive = function(level, "mp_level_receive")
        self.assertNotIn("gameplay.", receive)  # inbox acceptance cannot mutate combat/lifecycle
        self.assertNotIn("mp_match_died", receive)
        self.assertIn("mp_snapshot_reset(&r->online.snapshot)", level)
        self.assertIn("net_rate_reset(&r->online.remote[g].snapshot_rate)", level)


if __name__ == "__main__":
    unittest.main()
