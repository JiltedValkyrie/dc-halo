"""Real damage consumers, synthetic tags, strict/fast and MP off/on isolation."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class HumanDamage(unittest.TestCase):
    def test_host_damage_and_campaign_isolation(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        self.assertIsNotNone(cc)
        version = subprocess.run([cc, "--version"], capture_output=True, text=True, check=True).stdout.lower()
        clang = "clang" in version or "zig" in version
        sh4zam = Path(os.environ.get("SH4ZAM", ROOT / "third_party/SH4DER-PVR/third_party/sh4zam")) / "include"
        self.assertTrue((sh4zam / "sh4zam/shz_sh4zam.h").is_file())
        with tempfile.TemporaryDirectory(prefix="mp-human-damage-") as temp:
            for fast in (False, True):
                outputs = []
                for mp in (0, 1):
                    exe = Path(temp) / f"damage-{int(fast)}-{mp}.exe"
                    flags = ["-Wno-unknown-attributes"] if clang else []
                    if fast:
                        flags += ["-ffast-math"] + (["-Wno-nan-infinity-disabled"] if clang else [])
                    build = subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", *flags,
                        f"-DDCE_MULTIPLAYER={mp}", "-Dmemalign(a,n)=malloc(n)", "-Isrc", f"-I{sh4zam}",
                        "tests/mp_damage_test.c", "src/gameplay.c", "src/collision.c", "-lm", "-o", str(exe)],
                        cwd=ROOT, capture_output=True, text=True)
                    self.assertEqual(build.returncode, 0, build.stdout + build.stderr)
                    run = subprocess.run([str(exe)], cwd=ROOT, capture_output=True, text=True)
                    self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
                    self.assertIn("PASS damage campaign", run.stdout)
                    self.assertIn(f"gameplay state {(45024, 45040)[mp]} B", run.stdout)  # MP 46064: its camouflage fields + over_charging[GP_MAX_ACTORS] (cbcc7dc2 #68, +32 B, MP only);
                    # 45656 -> 45024 (MP 45672 -> 45040): #385 offset, grenade_throw_tick 256 -> 97 entries (GP_ENCOUNTER_SEEN + 1), -636 B, -632 B after the uint64 alignment pad
                    # 45272 -> 45656 (MP 45288 -> 45672): #385 left-hand grenade (4c6998b1: gren[GP_MAX_ACTORS] gains hand_set u8 + hand float[3] = 12 B a unit, +384 B, both builds)
                    # campaign 45272 -> 46048 -> 45272: #256 the unstick rule (its state then left gameplay_t for gameplay.c statics, runtime only, so a checkpoint copy carries none) (b005d413: unstick[GP_MAX_ACTORS] 24 B a unit + two u16 counters = +776 B, both builds); before that 45112 -> 45272: #140 campaign active camo (4edd7d62: actor_camo float[32] + actor_camo_on u8[32] = +160 B, GP_ACTOR_CAMO 0 in the MP build)
                    outputs.append(run.stdout.split(";")[0])
                    print(f"fast={int(fast)}, mp={mp}: {run.stdout.strip()}")
                self.assertEqual(outputs[0], outputs[1], "campaign impulse/update trace differs across MP builds")
