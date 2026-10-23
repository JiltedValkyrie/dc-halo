import importlib.util
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

spec = importlib.util.spec_from_file_location("image_launcher", Path(__file__).resolve().parents[1] / "launcher/launcher.py")
launcher = importlib.util.module_from_spec(spec)
spec.loader.exec_module(launcher)


class ImageLaunchTests(unittest.TestCase):
    def test_build_requires_halo2_before_running_tools(self):
        with patch.object(launcher, "load", return_value={}):
            with patch.object(launcher.subprocess, "call") as call:
                with self.assertRaises(SystemExit) as raised:
                    launcher.cmd_build(None)
                self.assertEqual(str(raised.exception), launcher.HALO2_REQUIRED)
                call.assert_not_called()

    def test_image_with_spaces_and_plugin_backup(self):
        with tempfile.TemporaryDirectory(prefix="dc image ") as directory:
            root = Path(directory)
            exe = root / "demul.exe"
            exe.touch()
            image = root / "Halo DCE.cdi"
            image.touch()
            (root / "plugins").mkdir()
            (root / "plugins/gdrImage.dll").touch()
            ini = root / "Demul.ini"
            original = b"[main]\r\nregion = 1\r\n[plugins]\r\ngdr = gdrCHD.dll\r\ngpu = gpuDX11.dll\r\n[files]\r\nroms0 = bios\\\r\n"
            ini.write_bytes(original)
            with patch.object(launcher.subprocess, "Popen") as spawn:
                launcher.launch_image({"DC_EMU": str(exe), "DC_IMAGE": str(image)})
                spawn.assert_called_once_with([str(exe.resolve()), "-run=dc", f"-image={image.resolve()}"], cwd=str(root.resolve()))
            self.assertEqual(ini.read_bytes(), original.replace(b"gdrCHD.dll", b"gdrImage.dll"))
            self.assertEqual((root / "Demul.ini.launcher-backup").read_bytes(), original)

    def test_built_time_and_age(self):
        with tempfile.TemporaryDirectory() as directory:
            image = Path(directory) / "halo-dce.cdi"
            self.assertIn("no image", launcher.image_built(image))
            image.touch()
            stamp = image.stat().st_mtime
            self.assertRegex(launcher.image_built(image, stamp + 5), r"^built \d{4}-\d\d-\d\d \d\d:\d\d:\d\d \(5 s ago\)$")
            self.assertIn("(3 min ago)", launcher.image_built(image, stamp + 200))
            self.assertIn("(2 h 1 min ago)", launcher.image_built(image, stamp + 7300))
            self.assertIn("(1 d 1 h ago)", launcher.image_built(image, stamp + 90000))

    def test_missing_image_does_not_start_emulator(self):
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "demul.exe"
            exe.touch()
            with patch.object(launcher.subprocess, "Popen") as spawn:
                with self.assertRaisesRegex(ValueError, "Image missing"):
                    launcher.launch_image({"DC_EMU": str(exe)}, Path(directory) / "missing.cdi")
                spawn.assert_not_called()

    def test_save_preserves_image_and_extra_configuration(self):
        with tempfile.TemporaryDirectory() as directory:
            with patch.object(launcher, "CFG", Path(directory) / "config.local"):
                cfg = {"DC_IMAGE": "my game.cdi", "MSYS2_ROOT": "custom msys"}
                launcher.save(cfg)
                self.assertIn("DC_IMAGE=my game.cdi", launcher.CFG.read_text())
                self.assertIn("MSYS2_ROOT=custom msys", launcher.CFG.read_text())
