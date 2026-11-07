"""PLAY_MODE=build (the launcher's Just build): a build that stops at the image. For the disc profile it is the emulator: same single full quality image, same cuts, same bake record."""
import importlib.util
import os
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


launcher = load("build_mode_launcher", ROOT / "launcher/launcher.py")
profile = load("build_mode_profile", ROOT / "tools/assets/disc_profile.py")


class Launcher(unittest.TestCase):
    def test_the_mode_is_offered_and_named(self):
        self.assertIn("build", launcher.MODES)
        self.assertEqual(launcher.MODE_NAMES["build"], "Just build")
        self.assertIn("build", launcher.MODE_TEXT)
        self.assertEqual(launcher.play_mode({"PLAY_MODE": "build"}), "build")
        self.assertEqual(launcher.play_mode({"PLAY_MODE": "nonsense"}), "emulator")

    def test_the_cores_keys_are_listed(self):
        for key in ("BAKE_RESERVE_THREADS", "LAST_BUILD_SECONDS", "LAST_BUILD_CORES"):
            self.assertIn(key, launcher.OPTION_KEYS)


class EveryMode(unittest.TestCase):
    """2026-11-06 (her traceback: KeyError 'build' at every refresh after she picked Just build): the REAL launcher.checklist, the controller's page
    models and a withdrawn window, once for each of MODES. The controller tests use a fake checklist, so a mode the real one forgot never ran there."""

    def setUp(self):
        directory = tempfile.TemporaryDirectory(prefix="every mode ")
        self.addCleanup(directory.cleanup)
        self.cfg_file = Path(directory.name) / "config.local"
        self.out = Path(directory.name) / "out"
        self.out.mkdir()

    def config(self, mode):
        self.cfg_file.write_text(f"PLAY_MODE={mode}\nDC_OUT={self.out}\nUPDATE_CHECK=no\n", encoding="utf-8")

    def test_checklist_for_every_mode_without_and_with_an_image(self):
        with patch.object(launcher, "CFG", self.cfg_file):
            for mode in launcher.MODES:
                for image in (False, True):
                    self.config(mode)
                    if image:
                        for i in launcher.built_images(launcher.load()):
                            i.parent.mkdir(parents=True, exist_ok=True)
                            (i.parent / i.name.replace("*", "1")).write_bytes(b"x")   # a pattern (no image yet) becomes one real name
                    steps = launcher.checklist(launcher.load())
                    self.assertEqual(steps[-1]["id"], "play", (mode, image))
                    self.assertTrue(steps[-1]["title"] and steps[-1]["detail"], (mode, image))
                    self.assertEqual(any(s["id"] == "emulator" for s in steps), mode == "emulator", mode)
                    launcher.next_step(steps)

    def test_page_models_and_a_withdrawn_window_for_every_mode(self):
        try:
            import tkinter
            probe = tkinter.Tk()
            probe.withdraw()
            probe.destroy()
        except Exception:
            self.skipTest("no display or no tkinter")
        controller = load("every_mode_controller", ROOT / "launcher/controller.py")
        gui = load("every_mode_gui", ROOT / "launcher/gui_tk.py")

        class Logic:   # the real launcher module, as cmd_gui hands it over
            def __getattr__(self, name):
                return getattr(launcher, name)
        with patch.object(launcher, "CFG", self.cfg_file):
            self.config("emulator")
            view = gui.TkView(lambda ui: controller.Controller(Logic(), ui, logical=8, clock=lambda t: "21:40"), version_text="v0.62", hidden=True)
            self.addCleanup(view.root.destroy)
            for mode in launcher.MODES:
                view.c.set_setting("PLAY_MODE", mode)   # the radio on SETUP: saves, then refreshes
                for page in ("play", "build", "setup", "settings"):
                    view.select_page(page)
                    view.root.update()
                self.assertEqual(launcher.play_mode(launcher.load()), mode)
                view.c.setup_model()
                view.c.play_model()


class DiscProfile(unittest.TestCase):
    def root_with(self, mode, cuts=None):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        config = Path(directory.name) / "config"
        config.mkdir()
        lines = [f"PLAY_MODE={mode}"] + ([f"DISC_CUTS={cuts}"] if cuts is not None else [])
        (config / "config.local").write_text("\n".join(lines) + "\n", encoding="utf-8")
        return directory.name

    def test_build_reads_as_the_emulator_with_the_same_cuts(self):
        env = {k: v for k, v in os.environ.items() if k not in ("PLAY_MODE", "DISC_CUTS")}
        with patch.dict(os.environ, env, clear=True):
            self.assertIn("build", profile.PLAY_MODES)
            root = self.root_with("build", "map_mono,music_rates,voice_rates")
            self.assertEqual(profile.play_mode(root), "emulator")
            self.assertEqual(profile.cuts(root), frozenset({"map_mono"}))   # the gdrom cuts are dropped, as for the emulator
            self.assertEqual(profile.cuts(root), profile.cuts(self.root_with("emulator", "map_mono,music_rates,voice_rates")))
            self.assertEqual(profile.play_mode(self.root_with("gdrom")), "gdrom")


if __name__ == "__main__":
    unittest.main()
