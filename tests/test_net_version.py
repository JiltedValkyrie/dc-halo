"""The connect check is the version value only (her rule 11-05): no disc read at connect, a different image still refused, and the staged bytes checked when the image is made."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

from tests.support import MAP, make_stage
from tools.assets.mp_maps import MP_MAPS
from tools.net import configure_directory, net_version, pvp_manifest as manifest

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))
VERSION = "Halo: DCE 0.5.5+7.abc1234"


class BuildTimeCheck(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix="net-version-")
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        make_stage(self.root, {"weapons.bin": bytes(range(256)) * 8})
        manifest.build(self.root, MAP)
        self.elf = self.root / "x.elf"
        core = net_version.source_version()
        self.long = f"Halo: DCE {core}+7.abc1234"
        self.elf.write_bytes(b"junk\0" + self.long.encode() + b"\0more")

    def test_values_match_what_was_staged(self):
        r = net_version.check(self.elf, self.root)
        self.assertEqual(r["version"], self.long)
        self.assertEqual(r["build"], net_version.build_value(self.long))
        self.assertIn(MAP, r["maps"])
        self.assertEqual(r["maps"][MAP][0], net_version.map_value(r["build"], list(MP_MAPS).index(MAP), MAP))

    def test_a_staged_file_changed_after_its_manifest_stops_the_image(self):
        target = self.root / MAP / "weapons.bin"
        body = bytearray(target.read_bytes()); body[10] ^= 1
        target.write_bytes(body)
        with self.assertRaisesRegex(net_version.VersionError, "differs from its manifest"):
            net_version.check(self.elf, self.root)

    def stage_config(self, version):
        (self.root / "DIRDCE.CFG").write_bytes(b"DCEDIR02" + version.to_bytes(2, "little") + bytes(40))

    def test_a_config_from_an_older_version_stops_the_image(self):
        current = configure_directory.network_version("dce")
        self.stage_config(current - 1)
        with self.assertRaisesRegex(net_version.VersionError, "DIRDCE.CFG: version"):
            net_version.check(self.elf, self.root)
        self.assertEqual(net_version.main(["--configs-only", str(self.root)]), 2)

    def test_a_config_at_the_source_version_passes(self):
        self.stage_config(configure_directory.network_version("dce"))
        net_version.check(self.elf, self.root)
        self.assertEqual(net_version.main(["--configs-only", str(self.root)]), 0)

    def test_a_missing_file_stops_the_image(self):
        (self.root / MAP / "weapons.bin").unlink()
        with self.assertRaisesRegex(net_version.VersionError, "not staged"):
            net_version.check(self.elf, self.root)

    def test_a_stage_with_no_manifest_stops_the_image(self):
        (self.root / MAP / manifest.MANIFEST_NAME).unlink()
        with self.assertRaisesRegex(net_version.VersionError, "no staged map"):
            net_version.check(self.elf, self.root)

    def test_elf_version_is_this_tree(self):
        self.elf.write_bytes(b"Halo: DCE 9.9.9+7.abc1234\0")
        with self.assertRaisesRegex(net_version.VersionError, "src/version.h says"):
            net_version.check(self.elf, self.root)
        self.elf.write_bytes(b"none")
        with self.assertRaisesRegex(net_version.VersionError, "0 version strings"):
            net_version.check(self.elf, self.root)


@unittest.skipUnless(CC, "host gcc unavailable")
class ConnectValues(unittest.TestCase):
    def test_no_disc_call_and_mismatch_refused_and_python_agrees(self):
        with tempfile.TemporaryDirectory(prefix="net-version-c-") as td:
            exe = Path(td) / "t"
            # mp_data_kos.c linked with no stub of a thread, file or disc call: it has none to make.
            subprocess.run([CC, "-std=c11", "-O1", "-Wall", "-Wextra", "-Werror", "-DDCE_MULTIPLAYER=1", "-DDCE_OPENCE=0", "-DSERIAL_VERBOSE=0",
                            "-Isrc", "tests/net_version_test.c", "src/net/mp_data_kos.c", "src/map.c", "-lm", "-o", str(exe)], check=True, cwd=ROOT, timeout=120)
            run = subprocess.run([str(exe)], capture_output=True, text=True, timeout=30)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("net_version PASS", run.stdout)
        build = int(re.search(r"^build ([0-9a-f]{8})$", run.stdout, re.M).group(1), 16)
        self.assertEqual(build, net_version.build_value(VERSION))
        rows = re.findall(r"^map (\d+) (\S+) ([0-9a-f]{8})$", run.stdout, re.M)
        self.assertGreaterEqual(len(rows), 13)
        for index, folder, value in rows:
            if 21 <= int(index) < 30:   # a Map Pack row: no /cd here, so not installed, and its value is 0 (the guest leaves with NET_R_MAP)
                self.assertEqual(int(value, 16), 0, folder)
                continue
            self.assertEqual(int(value, 16), net_version.map_value(build, int(index), folder), folder)
        self.assertEqual(len(MP_MAPS), 13)
        for index, folder in enumerate(MP_MAPS):   # the table's order is the wire's map index
            self.assertEqual(rows[index][1], folder)


class NoCheckLeft(unittest.TestCase):
    def test_no_network_path_hashes_the_disc(self):
        for name in ("src/mp_lobby.h", "src/net/menu_net.c", "src/net/directory_runtime.c", "src/main.c", "src/disc_prompt.c"):
            text = (ROOT / name).read_text(encoding="utf-8")
            for word in ("net_manifest_boot", "net_manifest_verify", "mp_data_background", "mp_data_hold", "pvp_manifest.bin"):
                self.assertNotIn(word, text, name)
        body = (ROOT / "src/net/mp_data_kos.c").read_text(encoding="utf-8")
        before_native = body[:body.index("#if DCE_OPENCE\n/* PARITYTEST")]
        for word in ("thd_create", "disc_fopen", "fopen(", "fread("):
            self.assertNotIn(word, before_native)

    def test_image_step_runs_the_check(self):
        recipe = (ROOT / "mk/mp.mk").read_text(encoding="utf-8")
        self.assertIn('tools/net/net_version.py "$(MP_TARGET)" "$(MP_DISC_ASSETS)"', recipe)


if __name__ == "__main__":
    unittest.main()
