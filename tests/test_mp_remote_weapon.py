"""Execute the remote weapon consumer with real weapon/gameplay code.

Synthetic tags and platform boundaries; no target, asset-load or runtime claim.
"""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def function(text, name):
    start = text.index(f"static {'int' if name == 'mp_fire_human_weapon' else 'void'} {name}(")
    return text[start:text.index("\n}\n", start) + 3]


class RemoteWeapon(unittest.TestCase):
    def test_host_weapon_and_owner_damage(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        self.assertIsNotNone(cc)
        version = subprocess.run([cc, "--version"], capture_output=True, text=True, check=True).stdout.lower()
        clang = "clang" in version or "zig" in version
        sh4zam = Path(os.environ.get("SH4ZAM", ROOT / "third_party/sh4zam")) / "include"
        self.assertTrue((sh4zam / "sh4zam/shz_sh4zam.h").is_file())
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        begin = level.index("typedef struct {\n    mp_net_ticket_t ticket;")
        online = level[begin:level.index("} mp_online_t;", begin) + len("} mp_online_t;")]
        generated = online + """
_Static_assert(sizeof(mp_online_t)==2656,"online state budget");
_Static_assert(sizeof(mp_online_t)<=sizeof(mp_nav_work_t),"reuse existing storage");
typedef struct {mp_match_t match;mp_online_t online;float pitch[7];gthrow_t gthrow[7];} mp_run_t;
static void mp_level_remote_move(mp_run_t *r,const net_action_t *a) {(void)r;motion_calls++;motion_flags=a->flags;}
""" + "\n".join(function(level, name) for name in (
            "mp_fire_human_weapon", "mp_level_remote_weapon", "mp_level_remote_tick"))
        with tempfile.TemporaryDirectory(prefix="mp-remote-weapon-") as temp:
            directory = Path(temp)
            (directory / "mp_remote_weapon_generated.h").write_text(generated, encoding="utf-8")
            for fast in (False, True):
                exe = directory / f"remote-weapon-{int(fast)}.exe"
                flags = ["-Wno-unknown-attributes"] if clang else []  # gameplay.c's GCC-only optimize attribute
                if fast:
                    flags += ["-ffast-math"] + (["-Wno-nan-infinity-disabled"] if clang else [])
                build = subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", *flags,
                    "-DDCE_MULTIPLAYER=1", "-Dmemalign(a,n)=malloc(n)", "-Isrc", f"-I{directory}", f"-I{sh4zam}",
                    "tests/mp_remote_weapon_test.c", "src/gameplay.c", "src/collision.c", "-lm", "-o", str(exe)],
                    cwd=ROOT, capture_output=True, text=True)
                self.assertEqual(build.returncode, 0, build.stdout + build.stderr)
                run = subprocess.run([str(exe)], cwd=ROOT, capture_output=True, text=True)
                self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
                self.assertIn("PASS remote weapon:", run.stdout)
                print(f"fast={int(fast)}: {run.stdout.strip()}")
