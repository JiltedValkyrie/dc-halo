"""Bounded online item residency; native gameplay and extracted level logic."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def function(text, name):
    start = re.search(r"^static (?:int|void|unsigned|uint32_t) " + name + r"\([^;{]*\) \{", text, re.M).start()
    return text[start:text.index("\n}\n", start) + 3]


class PickupResidency(unittest.TestCase):
    def run_fixture(self, local):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        self.assertIsNotNone(cc)
        version = subprocess.check_output([cc, "--version"], text=True).lower()
        clang = "clang" in version or "zig" in version
        sh4zam = Path(os.environ.get("SH4ZAM", ROOT / "third_party/SH4DER-PVR/third_party/sh4zam")) / "include"
        self.assertTrue((sh4zam / "sh4zam/shz_sh4zam.h").is_file())
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        with tempfile.TemporaryDirectory(prefix="mp-pickup-") as temp:
            directory = Path(temp)
            if local:
                source = directory / "local.c"
                source.write_text('''#define main gameplay_all_main
#include "gameplay_test.c"
#undef main
int main(void) {
    pickups_and_grenades(); powerups(); weapons_on_ground(); gameplay_release(&game);
    puts(failures ? "FAIL local pickups" : "PASS local pickups"); return failures != 0;
}
''', encoding="utf-8")
            else:
                source = ROOT / "tests/mp_pickup_residency_test.c"
                constants = re.search(r"^#define WPN_PLAYABLE[^\n]+", level, re.M).group() + "\n"
                (directory / "mp_pickup_generated.h").write_text(constants + "\n".join(function(level, name) for name in (
                    "mp_level_bot_slot", "mp_level_pickup_peers", "pickup_item_kind", "pickup_placement_id", "populate_pickups")), encoding="utf-8")
            for mp in ((0, 1) if local else (1,)):
                for fast in (False, True):
                    flags = ["-Wno-unknown-attributes"] if clang else []
                    if fast:
                        flags += ["-ffast-math"] + (["-Wno-nan-infinity-disabled"] if clang else [])
                    exe = directory / f"pickup-{mp}-{int(fast)}.exe"
                    build = subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror",
                        "-Wno-missing-field-initializers", *flags, f"-DDCE_MULTIPLAYER={mp}",
                        "-Dmemalign(a,n)=malloc(n)", "-Isrc", "-Itests", f"-I{directory}", f"-I{sh4zam}",
                        str(source), "src/gameplay.c", "src/weapon.c", "src/collision.c", "-lm", "-o", str(exe)],
                        cwd=ROOT, capture_output=True, text=True)
                    self.assertEqual(build.returncode, 0, build.stdout + build.stderr)
                    run = subprocess.run([str(exe)], cwd=ROOT, capture_output=True, text=True)
                    self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
                    self.assertIn("PASS local pickups" if local else "PASS pickup residency:", run.stdout)
                    print(f"mp={mp}, fast={int(fast)}: {run.stdout.strip()}")

    def test_two_humans_and_level_population(self):
        self.run_fixture(False)

    def test_existing_local_pickups(self):
        self.run_fixture(True)
