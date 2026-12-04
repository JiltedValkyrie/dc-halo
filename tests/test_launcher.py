import contextlib
import io
import importlib.util
import os
import subprocess
import time
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

spec = importlib.util.spec_from_file_location("image_launcher", Path(__file__).resolve().parents[1] / "launcher/launcher.py")
launcher = importlib.util.module_from_spec(spec)
spec.loader.exec_module(launcher)


class ImageLaunchTests(unittest.TestCase):
    def test_no_bake_effort_choice(self):
        # #316: every build bakes all maps at once (build-game.ps1 -BakeEffort 0, its default); an old BAKE_EFFORT line changes nothing
        self.assertFalse(hasattr(launcher, "BAKE_EFFORTS"))
        for cfg in ({}, {"BAKE_EFFORT": "Hunks (3 at a time, sequentially)"}, {"BAKE_EFFORT": "Max (Sequential)", "BUILD_CONTENT": "both"}):
            for _label, argv in launcher.build_steps(cfg):
                self.assertNotIn("-BakeEffort", " ".join(argv))
            self.assertEqual(launcher.build_steps(cfg), launcher.build_steps({k: v for k, v in cfg.items() if k != "BAKE_EFFORT"}))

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
            image = Path(directory) / "halo-dce-v0.3.8-b1.cdi"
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


def make_zip(path, members):
    import zipfile
    with zipfile.ZipFile(path, "w") as z:
        for name, data in members.items():
            z.writestr(name, data)


class UseNewestBuildTests(unittest.TestCase):
    """Her bug 2026-11-06: BUILD_CONTENT empty means campaign, out/ held only -full-mp images, and Use newest build said 'No built image found'."""

    def touch(self, out, name, age):
        path = Path(out) / name
        path.touch()
        os.utime(path, (time.time() - age, time.time() - age))
        return path

    def test_only_full_images_and_no_build_content_picks_the_newest_full_image(self):
        with tempfile.TemporaryDirectory() as out:
            self.touch(out, "halo-dce-v0.59-b2-full-mp0.15.cdi", 300)
            newest = self.touch(out, "halo-dce-v0.60-b3-full-mp0.15.cdi", 100)
            cfg = {"DC_OUT": out}   # BUILD_CONTENT not set
            self.assertEqual(launcher.build_content(cfg), "campaign")
            self.assertEqual(launcher.built_image(cfg), newest)   # Play with an empty image field takes it too
            path, message = launcher.newest_build(cfg)
            self.assertEqual(path, newest)
            self.assertEqual(message, "Newest build selected: halo-dce-v0.60-b3-full-mp0.15.cdi")

    def test_a_campaign_image_still_wins_for_campaign(self):
        with tempfile.TemporaryDirectory() as out:
            campaign = self.touch(out, "halo-dce-v0.55-b6.cdi", 500)
            self.touch(out, "halo-dce-v0.60-b3-full-mp0.15.cdi", 10)   # newer, but not the content asked for
            path, message = launcher.newest_build({"DC_OUT": out})
            self.assertEqual(path, campaign)
            self.assertEqual(message, "Newest build selected: halo-dce-v0.55-b6.cdi")

    def test_fallback_order_is_both_then_multiplayer_then_campaign_and_matches_parity_test_names(self):
        with tempfile.TemporaryDirectory() as out:
            self.touch(out, "halo-dce-v0.55-b6.cdi", 10)
            mp = self.touch(out, "halo-dce-v0.58-b4-mp0.15-PARITYTEST.cdi", 20)
            cfg = {"DC_OUT": out, "BUILD_CONTENT": "both"}
            with patch.object(launcher, "FULL_IMAGE_READY", True):
                self.assertEqual(launcher.built_image(cfg), mp)   # no full image: multiplayer (a PARITYTEST name is matched) before campaign
                full = self.touch(out, "halo-dce-v0.57-b3-full-mp0.15-PARITYTEST.cdi", 900)
                self.assertEqual(launcher.built_image(cfg), full)   # the chosen content's own image outranks newer ones of another content

    def test_an_explicit_content_never_falls_back_and_nothing_built_says_so(self):
        with tempfile.TemporaryDirectory() as out:
            self.touch(out, "halo-dce-v0.60-b3-full-mp0.15.cdi", 10)
            self.assertFalse(Path(launcher.built_image({"DC_OUT": out}, "campaign")).is_file())   # built_images asks per content: the strict pick
        with tempfile.TemporaryDirectory() as out:
            path, message = launcher.newest_build({"DC_OUT": out})
            self.assertIsNone(path)
            self.assertIn("No built image found", message)


class GdemuSingleImageTests(unittest.TestCase):
    """Her ruling (2026-10-26): the GDemu build never asks for a disc. GDemu = the Emulator image, byte for byte: the same build steps with the same
    arguments (no split, no DISC_ASSETS), one image; the game's single-image rule (src/disc_prompt.c) then turns every prompt off."""

    def test_gdemu_build_is_the_emulator_build(self):
        with tempfile.TemporaryDirectory() as out:
            gdemu = {"PLAY_MODE": "gdemu", "DC_OUT": out}
            emulator = {"PLAY_MODE": "emulator", "DC_OUT": out}
            self.assertEqual(launcher.build_steps(gdemu), launcher.build_steps(emulator))
            steps = launcher.build_steps(gdemu)
            self.assertFalse(any("Split" in label for label, _ in steps))
            self.assertFalse(any("DISC_ASSETS=" in arg for _, argv in steps for arg in argv))
            self.assertEqual(launcher.built_images(gdemu), launcher.built_images(emulator))
            self.assertEqual(len(launcher.built_images(gdemu)), 1)
            gdrom = launcher.build_steps({"PLAY_MODE": "gdrom", "DC_OUT": out})
            self.assertTrue(any("Split" in label for label, _ in gdrom))   # the release CD-Rs keep their two discs and prompts
            self.assertEqual(len(launcher.built_images({"PLAY_MODE": "gdrom", "DC_OUT": out})), 2)
        self.assertEqual(launcher.MODE_TEXT["gdemu"], launcher.MODE_TEXT["emulator"])
        self.assertIn("byte for byte the Emulator image", launcher.build_steps.__doc__)
        self.assertIn("disc_single_image", launcher.build_steps.__doc__)


class EmulatorChoiceTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix="emu choice ")
        self.root = Path(self.tmp.name)
        self.fly = self.root / "flycast" / ("flycast.exe" if os.name == "nt" else "flycast")
        self.demul = self.root / "demul" / "demul.exe"
        for exe in (self.fly, self.demul):
            exe.parent.mkdir()
            exe.touch()
        self.image = self.root / "Halo DCE.cdi"
        self.image.touch()
        self.cfg = {"FLYCAST_EXE": str(self.fly), "DC_EMU": str(self.demul), "DC_IMAGE": str(self.image)}

    def tearDown(self):
        self.tmp.cleanup()

    def test_flycast_is_first_and_the_default(self):
        self.assertEqual(launcher.EMULATORS[0], "flycast")
        self.assertEqual(launcher.pick_emulator(self.cfg), "flycast")
        self.assertEqual(launcher.pick_emulator({"DC_EMU": str(self.demul)}), "demul")   # only Demul found
        self.assertEqual(launcher.pick_emulator({}), "flycast")                           # none found: the error names Flycast
        self.assertEqual(launcher.pick_emulator({**self.cfg, "EMU": "DEMUL"}), "demul")   # a saved choice wins

    def test_chooser_asks_only_with_both_and_enter_takes_flycast(self):
        asked = []

        def ask(prompt):
            asked.append(prompt)
            return ""
        self.assertEqual(launcher.choose_emulator(self.cfg, ask), "flycast")
        self.assertIn("1) Flycast (default)", asked[0])
        self.assertEqual(launcher.choose_emulator(self.cfg, lambda _: "2"), "demul")
        self.assertEqual(launcher.choose_emulator(self.cfg, lambda _: "demul"), "demul")
        self.assertEqual(launcher.choose_emulator(self.cfg, lambda _: "nonsense"), "flycast")
        self.assertEqual(launcher.choose_emulator({"DC_EMU": str(self.demul)}, lambda _: self.fail("one emulator needs no question")), "demul")

    def test_flycast_command_line_is_exe_and_image_only(self):
        with patch.object(launcher.subprocess, "Popen") as spawn:
            launcher.launch_image(self.cfg)
            spawn.assert_called_once_with([str(self.fly.resolve()), str(self.image.resolve())], cwd=str(self.fly.resolve().parent))
        self.assertFalse((self.demul.parent / "Demul.ini").exists())   # Demul's files are not touched when Flycast runs

    def test_demul_stays_exactly_as_before_when_chosen(self):
        (self.demul.parent / "plugins").mkdir()
        (self.demul.parent / "plugins/gdrImage.dll").touch()
        (self.demul.parent / "Demul.ini").write_bytes(b"[plugins]\r\ngdr = gdrCHD.dll\r\n")
        with patch.object(launcher.subprocess, "Popen") as spawn:
            launcher.launch_image(self.cfg, emulator="demul")
            spawn.assert_called_once_with([str(self.demul.resolve()), "-run=dc", f"-image={self.image.resolve()}"], cwd=str(self.demul.resolve().parent))
        self.assertIn(b"gdrImage.dll", (self.demul.parent / "Demul.ini").read_bytes())

    def test_errors_name_the_missing_emulator(self):
        with patch.object(launcher.subprocess, "Popen") as spawn:
            with self.assertRaisesRegex(ValueError, "Flycast not found.*install flycast"):
                launcher.launch_image({"DC_IMAGE": str(self.image)})
            with self.assertRaisesRegex(ValueError, "Demul executable"):
                launcher.launch_image({"DC_IMAGE": str(self.image)}, emulator="demul")
            with self.assertRaisesRegex(ValueError, "Unknown emulator"):
                launcher.launch_image(self.cfg, emulator="mame")
            with self.assertRaisesRegex(ValueError, "Image missing"):
                launcher.launch_image(self.cfg, self.root / "none.cdi")
            spawn.assert_not_called()

    def test_run_command_flag(self):
        with patch.object(launcher, "load", return_value=self.cfg), patch.object(launcher, "launch_image") as launch:
            self.assertEqual(launcher.cmd_run(["--emu", "demul", "x.cdi"]), 0)
            launch.assert_called_once_with(self.cfg, "x.cdi", "demul")
            self.assertEqual(launcher.cmd_run(["--emu"]), 2)

    def test_guess_finds_sibling_emulators(self):
        repo = self.root / "dc-halo"
        repo.mkdir()
        with patch.object(launcher, "ROOT", repo):
            g = launcher.guess({})
        self.assertEqual(g["FLYCAST_EXE"], str(self.fly))
        self.assertEqual(g["DC_EMU"], str(self.demul))


class FlycastConsoleTests(unittest.TestCase):
    """The Play tab checkbox and `run --console`: Flycast's own serial console written to a log file, one run only (no emu.cfg change)."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix="flycast console ")
        self.root = Path(self.tmp.name)
        self.fly = self.root / "flycast" / "flycast.exe"
        self.demul = self.root / "demul" / "demul.exe"
        for exe in (self.fly, self.demul):
            exe.parent.mkdir()
            exe.touch()
        (self.demul.parent / "plugins").mkdir()
        (self.demul.parent / "plugins/gdrImage.dll").touch()
        self.demul_ini = self.demul.parent / "Demul.ini"
        self.demul_ini.write_bytes(b"[plugins]\r\ngdr = gdrImage.dll\r\n")
        self.image = self.root / "Halo DCE.cdi"
        self.image.touch()
        self.emu_cfg = self.fly.parent / "emu.cfg"
        self.emu_cfg_bytes = b"[config]\r\nDebug.SerialConsoleEnabled = no\r\n"
        self.emu_cfg.write_bytes(self.emu_cfg_bytes)
        self.cfg = {"FLYCAST_EXE": str(self.fly), "DC_EMU": str(self.demul), "DC_IMAGE": str(self.image), "EMU": "flycast",
                    "FLYCAST_LOG_DIR": str(self.root / "logs")}

    def tearDown(self):
        self.tmp.cleanup()

    def started(self, cfg, emulator=None):
        """The (argv, kwargs) that launch_image hands to Popen."""
        with patch.object(launcher.subprocess, "Popen") as spawn:
            launcher.launch_image(cfg, emulator=emulator)
            spawn.assert_called_once()
        return spawn.call_args[0][0], spawn.call_args[1]

    def test_the_serial_switch_is_flycasts_own_config_entry(self):
        # core/cfg/cl.cpp: -config section:key=value; core/hw/sh4/modules/serial.cpp reads Debug.SerialConsoleEnabled
        self.assertEqual(launcher.FLYCAST_CONSOLE_CONFIG, "config:Debug.SerialConsoleEnabled=yes")

    def test_unticked_is_exactly_the_command_line_as_before(self):
        exe, image = str(self.fly.resolve()), str(self.image.resolve())
        for value in (None, "", "0", "no"):
            cfg = dict(self.cfg)
            if value is not None:
                cfg["FLYCAST_CONSOLE"] = value
            argv, kwargs = self.started(cfg)
            self.assertEqual(argv, [exe, image])
            self.assertEqual(kwargs, {"cwd": str(self.fly.resolve().parent)})

    def test_ticked_adds_only_the_config_pair_before_the_image_and_redirects_to_a_log(self):
        exe, image = str(self.fly.resolve()), str(self.image.resolve())
        for value in ("1", "yes", "ON", "true"):
            argv, kwargs = self.started({**self.cfg, "FLYCAST_CONSOLE": value})
            self.assertEqual(argv, [exe, "-config", "config:Debug.SerialConsoleEnabled=yes", image])   # this fake exe is not a PE: no copy
            self.assertEqual(kwargs["cwd"], str(self.fly.resolve().parent))
            self.assertEqual(kwargs["stderr"], subprocess.STDOUT)   # "> log 2>&1"
            self.assertTrue(kwargs["stdout"].closed)   # the launcher let go of its handle: the child keeps its own
            self.assertEqual(kwargs.get("creationflags", 0), launcher.CREATE_NO_WINDOW if os.name == "nt" else 0)
        self.assertEqual(len(list((self.root / "logs").glob("*.txt"))), 4)   # a new file each run, none overwritten

    def test_log_name_is_date_version_build_time_like_the_existing_logs(self):
        at = time.struct_time((2026, 11, 1, 23, 58, 0, 6, 305, -1))
        image = self.root / "halo-dce-v0.5.3-b3-PARITYTEST.cdi"
        first = launcher.serial_log_path(self.cfg, image, at)
        self.assertEqual((first.parent, first.name), (self.root / "logs", "20261101-v0.5.3b3-2358.txt"))
        first.write_bytes(b"x")
        self.assertEqual(launcher.serial_log_path(self.cfg, image, at).name, "20261101-v0.5.3b3-2358-2.txt")   # same minute: never overwrite
        self.assertEqual(launcher.serial_log_path(self.cfg, self.root / "My Game.cdi", at).name, "20261101-My_Game-2358.txt")

    def test_log_folder_defaults_to_dc_halo_logs_beside_the_repo(self):
        self.assertEqual(launcher.serial_log_dir({}), launcher.ROOT.parent / "dc-halo-logs")
        self.assertEqual(launcher.serial_log_dir({"FLYCAST_LOG_DIR": "elsewhere"}), Path("elsewhere"))

    @unittest.skipUnless(os.name == "nt", "the PE subsystem copy is Windows only")
    def test_console_copy_flips_only_the_subsystem_in_a_copy_beside_the_exe(self):
        pe = 0x80
        data = bytearray(0x400)
        data[0x3C:0x40] = pe.to_bytes(4, "little")
        data[pe:pe + 4] = b"PE\0\0"
        off = pe + 24 + 68
        data[off:off + 2] = (2).to_bytes(2, "little")   # IMAGE_SUBSYSTEM_WINDOWS_GUI
        data[0x300:0x304] = b"keep"
        self.fly.write_bytes(bytes(data))
        before = self.fly.read_bytes()
        copy = launcher.console_copy(self.fly)
        self.assertEqual(copy.parent, self.fly.parent)
        self.assertNotEqual(copy, self.fly)
        self.assertEqual(self.fly.read_bytes(), before)   # original untouched
        flipped = bytearray(before)
        flipped[off:off + 2] = (3).to_bytes(2, "little")
        self.assertEqual(copy.read_bytes(), bytes(flipped))
        self.assertEqual(launcher.console_copy(self.fly), copy)   # reused, not rebuilt
        self.assertEqual(launcher.console_copy(copy), copy)   # already a console exe
        self.assertFalse(list(self.fly.parent.glob("*.part")))
        argv, _ = self.started({**self.cfg, "FLYCAST_CONSOLE": "1"})
        self.assertEqual(argv[0], str(copy.resolve()))

    def test_ticked_never_touches_emu_cfg_or_leaves_a_backup(self):
        before = sorted(p.name for p in self.fly.parent.iterdir())
        self.started({**self.cfg, "FLYCAST_CONSOLE": "1"})
        self.assertEqual(self.emu_cfg.read_bytes(), self.emu_cfg_bytes)
        self.assertEqual(sorted(p.name for p in self.fly.parent.iterdir()), before)

    def test_demul_is_unchanged_by_the_tick(self):
        original = self.demul_ini.read_bytes()
        argv, _ = self.started({**self.cfg, "FLYCAST_CONSOLE": "1"}, emulator="demul")
        self.assertEqual(argv, [str(self.demul.resolve()), "-run=dc", f"-image={self.image.resolve()}"])
        self.assertEqual(self.demul_ini.read_bytes(), original)

    def test_flycast_argv_is_exe_and_image_unless_asked(self):
        self.assertEqual(launcher.flycast_argv("a.exe", "b.cdi"), ["a.exe", "b.cdi"])
        self.assertEqual(launcher.flycast_argv("a.exe", "b.cdi", False), ["a.exe", "b.cdi"])
        self.assertEqual(launcher.flycast_argv("a.exe", "b.cdi", True), ["a.exe", "-config", launcher.FLYCAST_CONSOLE_CONFIG, "b.cdi"])

    def test_flycast_keyboard_mouse_values(self):
        """#507: FLYCAST_KM = per-run -config values (mouse port B, keyboard port C, every PC device Flycast lists); emu.cfg is only read."""
        self.assertFalse(launcher.flycast_km_on({}))
        for value in ("1", "yes", "on", "TRUE"):
            self.assertTrue(launcher.flycast_km_on({"FLYCAST_KM": value}))
        self.assertFalse(launcher.flycast_km_on({"FLYCAST_KM": "0"}))
        self.assertEqual(launcher.flycast_km_values({}, self.fly), ())
        base = ["input:device2=6", "input:device3=5", "input:maple_sdl_keyboard=2", "input:maple_sdl_mouse=1"]
        self.assertEqual(launcher.flycast_km_config(""), base)
        text = "[input]\ndevice1 = 0\nmaple_sdl_keyboard = 0\nmaple_raw_keyboard_ab12 = 0\n maple_raw_mouse_cd34 = 0\nmaple_sdl_joystick_0 = 0\n"
        self.assertEqual(launcher.flycast_km_config(text), base[:2] + ["input:maple_raw_keyboard_ab12=2", "input:maple_raw_mouse_cd34=1"] + base[2:])
        hid_k = "maple_raw_keyboard_VID_046D&PID_C31C&MI_00#7&2b8e0c4e&0&0000#{884b96c3-56ef-11d1-bc8c-00a0c91405dd}"   # core/windows/rawinput.cpp
        hid_m = "maple_raw_mouse_VID_046D&PID_C077&MI_00#8&1f2a3b4c&0&0000#{378de44c-56ef-11d1-bc8c-00a0c91405dd}"
        real = f"[input]\n{hid_k} = 0\n{hid_m} = 0\nmaple_raw_keyboard_other = 4\n"
        self.assertEqual(launcher.flycast_km_config(real), base[:2] + sorted(
            [f"input:{hid_k}=2", f"input:{hid_m}=1", "input:maple_raw_keyboard_other=2", base[2], base[3]], key=lambda v: v.split("=")[0]))
        self.emu_cfg.write_text(text, encoding="utf-8")
        before = self.emu_cfg.read_bytes()
        km = launcher.flycast_km_values({"FLYCAST_KM": "1"}, self.fly)
        self.assertEqual(len(km), 6)
        self.assertEqual(self.emu_cfg.read_bytes(), before)
        self.assertEqual(launcher.flycast_km_values({"FLYCAST_KM": "1"}, self.root / "none" / "flycast.exe"), tuple(base))
        self.assertEqual(launcher.flycast_argv("a.exe", "b.cdi", extra=km[:2]), ["a.exe", "-config", km[0], "-config", km[1], "b.cdi"])
        self.assertEqual(launcher.flycast_argv("a.exe", "b.cdi", True, km[:1]), ["a.exe", "-config", launcher.FLYCAST_CONSOLE_CONFIG, "-config", km[0], "b.cdi"])
        self.assertIn("FLYCAST_KM", launcher.OPTION_KEYS)
        self.assertNotIn("FLYCAST_KM", launcher.KEYS)
        example = (Path(launcher.__file__).resolve().parents[1] / "config" / "paths.example.cfg").read_text(encoding="utf-8")
        self.assertIn("\nFLYCAST_KM=\n", example)

    def test_launch_adds_km_values_only_when_on(self):
        argv, _ = self.started({**self.cfg, "FLYCAST_KM": "1"})
        self.assertEqual(argv[0], str(self.fly.resolve()))
        self.assertEqual(argv[-1], str(self.image.resolve()))
        self.assertIn("input:device2=6", argv)
        self.assertEqual(argv[1::2][:2], ["-config", "-config"])
        argv, _ = self.started({**self.cfg, "FLYCAST_KM": "0"})
        self.assertEqual(argv, [str(self.fly.resolve()), str(self.image.resolve())])

    def test_run_km_flag_is_this_run_only(self):
        with patch.object(launcher, "load", return_value=dict(self.cfg)), patch.object(launcher, "launch_image") as launch:
            self.assertEqual(launcher.cmd_run(["--km", "x.cdi"]), 0)
            cfg, image, emulator = launch.call_args[0]
            self.assertEqual((cfg["FLYCAST_KM"], image, emulator), ("1", "x.cdi", None))
            self.assertNotIn("FLYCAST_KM", self.cfg)
            launch.reset_mock()
            self.assertEqual(launcher.cmd_run(["x.cdi"]), 0)
            self.assertNotIn("FLYCAST_KM", launch.call_args[0][0])

    def test_saved_value_reads_as_on_or_off(self):
        for value in ("1", "yes", "on", "TRUE"):
            self.assertTrue(launcher.flycast_console_on({"FLYCAST_CONSOLE": value}))
        for cfg in ({}, {"FLYCAST_CONSOLE": ""}, {"FLYCAST_CONSOLE": "0"}, {"FLYCAST_CONSOLE": "no"}):
            self.assertFalse(launcher.flycast_console_on(cfg))

    def test_checkbox_is_live_only_when_play_starts_flycast(self):
        self.assertTrue(launcher.console_allowed({**self.cfg, "EMU": "flycast"}))
        self.assertFalse(launcher.console_allowed({**self.cfg, "EMU": "demul"}))
        self.assertTrue(launcher.console_allowed({**self.cfg, "EMU": "ask"}))   # Flycast may be the answer
        self.assertTrue(launcher.console_allowed({"EMU": ""}))   # nothing found: Play would say Flycast is missing
        self.assertFalse(launcher.console_allowed({"DC_EMU": str(self.demul)}))   # EMU empty, only Demul found: Play starts Demul
        self.assertFalse(launcher.console_allowed({"EMU": "", "FLYCAST_EXE": "", "DC_EMU": str(self.demul)}))
        self.assertTrue(launcher.console_allowed({"EMU": "", "FLYCAST_EXE": str(self.fly), "DC_EMU": str(self.demul)}))   # Flycast first

    def test_run_console_flag_is_this_run_only(self):
        with patch.object(launcher, "load", return_value=dict(self.cfg)), patch.object(launcher, "launch_image") as launch:
            self.assertEqual(launcher.cmd_run(["--console", "x.cdi"]), 0)
            cfg, image, emulator = launch.call_args[0]
            self.assertEqual((cfg["FLYCAST_CONSOLE"], image, emulator), ("1", "x.cdi", None))
            self.assertNotIn("FLYCAST_CONSOLE", self.cfg)
            launch.reset_mock()
            self.assertEqual(launcher.cmd_run(["x.cdi"]), 0)
            self.assertNotIn("FLYCAST_CONSOLE", launch.call_args[0][0])

    def test_run_console_with_demul_says_it_starts_as_usual(self):
        with patch.object(launcher, "load", return_value=dict(self.cfg)), patch.object(launcher, "launch_image") as launch:
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                self.assertEqual(launcher.cmd_run(["--console", "--emu", "demul", "x.cdi"]), 0)
        self.assertIn("Demul has no such console", out.getvalue())
        self.assertEqual(launch.call_args[0][2], "demul")

    def test_setting_is_a_flag_not_a_settings_path(self):
        self.assertNotIn("FLYCAST_CONSOLE", launcher.KEYS)   # no Entry row, no path check in the doctor
        self.assertIn("FLYCAST_CONSOLE", launcher.OPTION_KEYS)
        example = (Path(launcher.__file__).resolve().parents[1] / "config" / "paths.example.cfg").read_text(encoding="utf-8")
        self.assertIn("\nFLYCAST_CONSOLE=\n", example)

    def test_saving_keeps_the_saved_flag(self):
        saved = launcher.gui_config_to_save({"FLYCAST_CONSOLE": "1", "EMU": "flycast"}, {"EMU": "flycast"}, "", "")
        self.assertEqual(saved["FLYCAST_CONSOLE"], "1")


class InstallOfferTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix="install offer ")
        self.root = Path(self.tmp.name)
        self.zip = self.root / "dl" / "flycast-win64-9.9.zip"
        self.zip.parent.mkdir()
        make_zip(self.zip, {"flycast.exe": b"MZ fake"})
        self.release = {"tag_name": "v9.9", "assets": [
            {"name": "flycast-x86_64.AppImage", "browser_download_url": "https://example.invalid/a"},
            {"name": "flycast-win64-9.9.zip", "browser_download_url": "https://example.invalid/w"}]}
        self.urls = []
        (self.root / "tmp").mkdir()
        self.temp = patch.object(tempfile, "tempdir", str(self.root / "tmp"))   # the kept download folder lands here, not in the real TEMP
        self.temp.start()

    def tearDown(self):
        self.temp.stop()
        self.tmp.cleanup()

    def fetch(self, _url):
        return self.release

    def download(self, url, dest):
        self.urls.append(url)
        Path(dest).write_bytes(self.zip.read_bytes())

    def test_release_install_asks_then_extracts_into_a_new_folder(self):
        dest = self.root / "flycast"
        exe = launcher.install_flycast_release(dest, lambda _: "y", self.fetch, self.download)
        self.assertEqual(self.urls, ["https://example.invalid/w"])   # the win64 zip, not the AppImage
        self.assertEqual(exe, dest / "flycast.exe")
        self.assertEqual(exe.read_bytes(), b"MZ fake")

    def test_release_install_declined_extracts_nothing(self):
        dest = self.root / "flycast"
        out = io.StringIO()
        with contextlib.redirect_stdout(out), self.assertRaisesRegex(ValueError, "Cancelled"):
            launcher.install_flycast_release(dest, lambda _: "n", self.fetch, self.download)
        self.assertFalse(dest.exists())
        self.assertIn("The download is kept in", out.getvalue())   # a failed install still says where the zip is

    def test_a_network_failure_is_a_clear_message(self):
        def offline(_url):
            raise launcher.urllib.error.URLError("no route")
        with self.assertRaisesRegex(ValueError, "Could not read the Flycast release list.*internet"):
            launcher.install_flycast_release(self.root / "f", lambda _: "y", offline, self.download)

        def broken(url, dest):
            raise launcher.urllib.error.URLError("reset")
        with contextlib.redirect_stdout(io.StringIO()), self.assertRaisesRegex(ValueError, "download failed"):
            launcher.install_flycast_release(self.root / "f", lambda _: "y", self.fetch, broken)

    def test_a_truncated_download_is_a_clear_message(self):
        with contextlib.redirect_stdout(io.StringIO()), self.assertRaisesRegex(ValueError, "not a valid zip"):
            launcher.install_flycast_release(self.root / "f", lambda _: "y", self.fetch, lambda url, dest: Path(dest).write_bytes(b"PK\x03\x04 cut"))
        self.assertFalse((self.root / "f").exists())

    def test_release_install_never_overwrites(self):
        dest = self.root / "flycast"
        dest.mkdir()
        (dest / "flycast.exe").write_bytes(b"mine")
        with self.assertRaisesRegex(ValueError, "not overwriting"):
            launcher.install_flycast_release(dest, lambda _: "y", self.fetch, self.download)
        self.assertEqual((dest / "flycast.exe").read_bytes(), b"mine")

    def test_unsafe_archive_paths_are_refused(self):
        make_zip(self.zip, {"flycast.exe": b"x", "../evil.txt": b"x"})
        with self.assertRaisesRegex(ValueError, "unsafe"):
            launcher.install_flycast_release(self.root / "f", lambda _: "y", self.fetch, self.download)
        self.assertFalse((self.root / "evil.txt").exists())

    def test_bios_is_copied_after_yes_and_never_overwritten(self):
        exe = self.root / "flycast" / "flycast.exe"
        exe.parent.mkdir()
        bios_dir = self.root / "bios"
        bios_dir.mkdir()
        (bios_dir / "dc_boot.bin").write_bytes(b"boot")
        cfg = {"DC_BIOS_DIR": str(bios_dir)}
        self.assertIsNone(launcher.offer_flycast_bios(exe, cfg, lambda _: "n"))
        self.assertFalse((exe.parent / "data" / "dc_boot.bin").exists())
        target = launcher.offer_flycast_bios(exe, cfg, lambda _: "y")
        self.assertEqual(target.read_bytes(), b"boot")
        self.assertTrue((bios_dir / "dc_boot.bin").exists())          # a copy, the original stays
        target.write_bytes(b"edited")
        self.assertIsNone(launcher.offer_flycast_bios(exe, cfg, lambda _: self.fail("already there: no question")))
        self.assertEqual(target.read_bytes(), b"edited")

    def test_source_build_refuses_a_folder_that_is_not_a_checkout(self):
        dest = self.root / "flycast"
        dest.mkdir()
        (dest / "mine.txt").write_text("x")
        calls = []
        with patch.object(launcher.shutil, "which", return_value="tool"):
            with self.assertRaisesRegex(ValueError, "not touching it"):
                launcher.install_flycast_build(dest, lambda _: "y", lambda cmd: calls.append(cmd) or 0)
        self.assertEqual(calls, [])
        self.assertEqual((dest / "mine.txt").read_text(), "x")

    def test_source_build_on_an_existing_checkout_only_updates_submodules(self):
        dest = self.root / "flycast"
        (dest / ".git").mkdir(parents=True)
        calls = []
        with patch.object(launcher.shutil, "which", return_value="tool"):
            launcher.install_flycast_build(dest, lambda _: "y", lambda cmd: calls.append(cmd) or 0)
        self.assertEqual(calls[0][:5], ["git", "-C", str(dest), "submodule", "update"])
        self.assertTrue(all("clone" not in c for c in calls))

    def test_nothing_is_run_without_a_yes(self):
        ran = []
        with patch.object(launcher, "missing_tools", return_value=[("kos", "x"), ("sh4zam", "y")]), \
                patch.object(launcher, "run_installer", side_effect=lambda *a: ran.append(a)):
            launcher.offer_missing({"DC_EMU": __file__}, lambda _: "n")
        self.assertEqual(ran, [])

    def test_demul_is_explained_not_fetched(self):
        with patch("builtins.print") as shown, patch.object(launcher.urllib.request, "urlopen") as net:
            launcher.explain_demul()
        net.assert_not_called()
        self.assertIn(launcher.DEMUL_URL, " ".join(str(c) for c in shown.call_args_list))

    def test_launcher_never_deletes_and_setup_repos_takes_only(self):
        source = Path(launcher.__file__).read_text(encoding="utf-8")
        for word in ("rmtree", "os.remove", ".unlink(", "os.rmdir", "symlink", "mklink"):
            self.assertNotIn(word, source)
        script = (Path(launcher.__file__).resolve().parents[1] / "tools" / "setup-repos.ps1").read_text(encoding="utf-8")
        self.assertIn("[string[]]$Only", script)
