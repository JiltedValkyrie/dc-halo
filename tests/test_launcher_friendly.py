import contextlib
import importlib.util
import io
import os
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("friendly_launcher", ROOT / "launcher/launcher.py")
launcher = importlib.util.module_from_spec(spec)
spec.loader.exec_module(launcher)


def run(fn, *args):
    out = io.StringIO()
    with contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
        code = fn(*args)
    return code, out.getvalue()


class Sandbox(unittest.TestCase):
    """A temp config.local and a clean environment: no test reads or writes the real one."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix="launcher_friendly_")
        self.root = Path(self.tmp.name)
        self.patches = [patch.object(launcher, "CFG", self.root / "config" / "config.local"),
                        patch.dict(os.environ, {k: "" for k in (*launcher.KEYS, "DC_IMAGE")}),
                        patch.object(launcher, "msys2_missing_packages", return_value=[])]   # #317's MSYS2 check reads this PC: test_first_run_317.py covers it
        for p in self.patches:
            p.start()
        self.iso1 = self.root / "ce.iso"
        self.iso2 = self.root / "h2.iso"
        self.iso1.touch()
        self.iso2.touch()

    def tearDown(self):
        for p in reversed(self.patches):
            p.stop()
        self.tmp.cleanup()


class ChecklistTests(Sandbox):
    def test_first_run_starts_with_the_discs_and_names_one_next_step(self):
        steps = launcher.checklist({"DC_OUT": str(self.root / "out")})
        self.assertEqual([s["id"] for s in steps], ["disc_ce", "disc_h2", "tools", "mode", "content", "emulator", "build", "play"])
        self.assertFalse(steps[0]["ok"])
        self.assertIn("setup", steps[0]["fix"])
        self.assertEqual(launcher.next_step(steps)["id"], "disc_ce")
        self.assertFalse(steps[-1]["ready"])

    def test_discs_chosen_move_the_next_step_on(self):
        cfg = {"HALO_XISO": str(self.iso1), "HALO2_XISO": str(self.iso2), "DC_OUT": str(self.root / "out")}
        steps = launcher.checklist(cfg)
        self.assertTrue(steps[0]["ok"] and steps[1]["ok"])
        self.assertNotIn(launcher.next_step(steps)["id"], ("disc_ce", "disc_h2"))

    def test_a_saved_path_that_vanished_says_so(self):
        steps = launcher.checklist({"HALO_XISO": str(self.root / "gone.iso"), "DC_OUT": str(self.root)})
        self.assertFalse(steps[0]["ok"])
        self.assertIn("does not exist", steps[0]["fix"])

    def test_play_is_the_next_step_only_when_all_before_it_are_done(self):
        exe = self.root / "flycast.exe"
        exe.touch()
        out = self.root / "out"
        out.mkdir()
        (out / "halo-dce-v0.3.8-b1.cdi").touch()
        cfg = {"HALO_XISO": str(self.iso1), "HALO2_XISO": str(self.iso2), "FLYCAST_EXE": str(exe), "DC_OUT": str(out), "PLAY_MODE": "emulator"}
        with patch.object(launcher, "run_checks", return_value=[]):
            steps = launcher.checklist(cfg)
        self.assertTrue(steps[-1]["ready"])
        self.assertEqual(launcher.next_step(steps)["id"], "play")
        self.assertIn("halo-dce-v0.3.8-b1.cdi", {s["id"]: s for s in steps}["build"]["detail"])

    def test_status_prints_the_checklist_and_a_next_line(self):
        code, text = run(launcher.cmd_status, None)
        self.assertEqual(code, 0)
        self.assertIn("1. Halo CE disc", text)
        self.assertRegex(text, r"Next: Halo CE disc:\s+python launcher/launcher.py setup")


class DoctorTests(Sandbox):
    def test_every_failure_is_followed_by_a_fix_line(self):
        code, text = run(launcher.cmd_doctor, None)
        self.assertEqual(code, 1)
        lines = text.splitlines()
        for i, line in enumerate(lines):
            if line.startswith("[FAIL]"):
                self.assertTrue(lines[i + 1].strip().startswith("->"), line)
        self.assertIn("Halo CE disc (HALO_XISO) not set", text)

    def test_an_environment_override_is_called_out(self):
        with patch.dict(os.environ, {"HALO_XISO": str(self.iso1)}):
            _, text = run(launcher.cmd_doctor, None)
        self.assertIn("HALO_XISO comes from the environment", text)


class SetupTests(Sandbox):
    def test_setup_asks_for_the_discs_and_does_not_persist_environment_values(self):
        answers = iter([str(self.iso1), str(self.iso2), "", "", "n"])   # "How do you want to play?" and "What do you want to build?": Enter
        asked = []

        def ask(prompt):
            asked.append(prompt)
            return next(answers)
        with patch.dict(os.environ, {"KOS_BASE": "/from/env"}), patch.object(launcher, "_ask", ask), \
                patch.object(launcher, "guess", return_value={"DC_OUT": str(self.root / "out"), "KOS_CC_BASE": "/cc", "KOS_BASE": "/guess"}), \
                patch.object(launcher.sys.stdin, "isatty", return_value=False):
            run(launcher.cmd_setup, None)
        saved = launcher.load_file()
        self.assertEqual(saved["HALO_XISO"], str(self.iso1))
        self.assertEqual(saved["HALO2_XISO"], str(self.iso2))
        self.assertEqual(saved["PLAY_MODE"], "emulator")
        self.assertEqual(saved["BUILD_CONTENT"], "campaign")   # F15.content: Enter keeps the campaign build
        self.assertNotIn("/from/env", launcher.CFG.read_text())
        self.assertEqual(sum("Halo" in a and "disc" in a for a in asked), 2)   # discs asked in plain words
        self.assertTrue(any("How do you want to play?" in a for a in asked))
        self.assertFalse(any("EMU" in a for a in asked))                       # advanced settings stay behind one question

    def test_closed_keyboard_is_a_message_not_a_traceback(self):
        with patch("builtins.input", side_effect=EOFError):
            with self.assertRaisesRegex(SystemExit, "No keyboard"):
                launcher.cmd_setup(None)

    def test_load_file_ignores_environment(self):
        launcher.save({"HALO_XISO": "a"})
        with patch.dict(os.environ, {"HALO_XISO": "b"}):
            self.assertEqual(launcher.load_file()["HALO_XISO"], "a")
            self.assertEqual(launcher.load()["HALO_XISO"], "b")


class BuildTests(Sandbox):
    def test_problems_are_plain_and_checked_before_any_step(self):
        self.assertEqual(launcher.build_problem({}), launcher.HALO2_REQUIRED)
        self.assertIn("HALO_XISO is required", launcher.build_problem({"HALO2_XISO": str(self.iso2)}))
        self.assertIn("not found", launcher.build_problem({"HALO_XISO": str(self.root / "x.iso"), "HALO2_XISO": str(self.iso2)}))
        both = {"HALO_XISO": str(self.iso1), "HALO2_XISO": str(self.iso2)}
        self.assertIn("not set up yet", launcher.build_problem(both))
        self.assertIn("not built yet", launcher.build_problem({**both, "KOS_BASE": str(self.root)}))
        kos = self.root / "kos"
        (kos / "lib" / "dreamcast").mkdir(parents=True)
        (kos / "lib" / "dreamcast" / "libkallisti.a").touch()
        self.assertIsNone(launcher.build_problem({**both, "KOS_BASE": str(kos)}))

    def test_build_stops_at_the_first_failing_step_and_says_which(self):
        # the machine-wide build lock is mocked: a real build or bake running elsewhere made cmd_build return 1 instead of the step's 3
        calls = []
        with patch.object(launcher, "load", return_value={}), patch.object(launcher, "build_problem", return_value=None), \
                patch.object(launcher, "missing_build_deps", return_value=[]), patch.object(launcher, "prepare_build_env"), patch.object(launcher, "acquire_build_lock", return_value=(True, "")), patch.object(launcher, "release_build_lock"), patch.object(launcher, "build_lock_problem", return_value=None), \
                patch.object(launcher.subprocess, "call", side_effect=lambda argv, env=None: calls.append(argv) or (3 if len(calls) == 2 else 0)):
            code, text = run(launcher.cmd_build, None)
        self.assertEqual(code, 3)
        self.assertEqual(len(calls), 2)
        self.assertIn("Build stopped in step 2", text)

    def test_streaming_sends_lines_and_stops_on_failure(self):
        class Proc:
            def __init__(self, lines, code):
                self.stdout, self._code = iter(lines), code

            def wait(self):
                return self._code
        plans = iter([Proc(["a\n", "b\n"], 0), Proc(["boom\n"], 5), Proc(["never\n"], 0)])
        seen = []
        code = launcher.run_streaming([("one", ["x"]), ("two", ["y"]), ("three", ["z"])], {}, seen.append, lambda *a, **k: next(plans))
        self.assertEqual(code, 5)
        text = "".join(seen)
        self.assertIn("a\n", text)
        self.assertIn("boom", text)
        self.assertNotIn("never", text)
        self.assertIn("Build stopped in step 2 (two)", text)


class PlayModeTests(Sandbox):
    def ready_cfg(self, mode, **extra):
        out = self.root / "out"
        out.mkdir(exist_ok=True)
        return {"HALO_XISO": str(self.iso1), "HALO2_XISO": str(self.iso2), "DC_OUT": str(out), "PLAY_MODE": mode, **extra}

    def steps(self, cfg):
        with patch.object(launcher, "run_checks", return_value=[]):
            return {s["id"]: s for s in launcher.checklist(cfg)}

    def test_the_three_ways_are_worded_as_asked(self):
        menu = launcher.mode_menu()
        self.assertIn("Emulator: creates a single image, no disc swap", menu)
        self.assertIn("GDemu: creates a single image, no disc swap", menu)
        self.assertIn("GD-ROM (CD-R): creates two disc images, the game is split between them, disc swapping", menu)

    def test_the_question_takes_a_number_a_name_or_enter(self):
        self.assertEqual(launcher.choose_mode({}, lambda _: "3"), "gdrom")
        self.assertEqual(launcher.choose_mode({}, lambda _: "gdemu"), "gdemu")
        self.assertEqual(launcher.choose_mode({}, lambda _: ""), "emulator")
        self.assertEqual(launcher.choose_mode({"PLAY_MODE": "gdrom"}, lambda _: ""), "gdrom")
        self.assertEqual(launcher.choose_mode({}, lambda _: "9"), "emulator")

    def test_the_emulator_setting_keeps_both_and_can_ask(self):
        both = {"FLYCAST_EXE": "f", "DC_EMU": "d"}
        self.assertEqual(launcher.choose_emu_setting(both, lambda _: "3"), "ask")
        self.assertEqual(launcher.choose_emu_setting(both, lambda _: "2"), "demul")
        self.assertEqual(launcher.choose_emu_setting({"EMU": "ask"}, lambda _: ""), "ask")
        self.assertEqual(launcher.pick_emulator({"EMU": "ask", "DC_EMU": "x"}), "flycast")   # "ask" is not a program: the chooser decides

    def test_not_chosen_yet_is_an_open_step_that_comes_before_the_emulator(self):
        steps = launcher.checklist({"HALO_XISO": str(self.iso1), "HALO2_XISO": str(self.iso2), "DC_OUT": str(self.root)})
        ids = [s["id"] for s in steps]
        self.assertLess(ids.index("mode"), ids.index("emulator"))
        self.assertFalse(steps[ids.index("mode")]["ok"])
        self.assertIn("GD-ROM (CD-R): creates two disc images", steps[ids.index("mode")]["detail"])

    def test_emulator_step_exists_only_for_the_emulator(self):
        self.assertIn("emulator", self.steps(self.ready_cfg("emulator")))
        for mode in ("gdemu", "gdrom"):
            self.assertNotIn("emulator", self.steps(self.ready_cfg(mode)))

    def test_doctor_does_not_ask_for_an_emulator_without_one(self):
        checks = launcher.run_checks(self.ready_cfg("gdemu"))
        self.assertFalse([c for c in checks if c[3] == "emulator" and c[0] == "FAIL"])
        self.assertTrue([c for c in launcher.run_checks(self.ready_cfg("emulator")) if c[3] == "emulator" and c[0] == "FAIL"])

    def test_a_chosen_emulator_that_is_missing_is_a_failure_with_a_fix(self):
        fly = self.root / "flycast.exe"
        fly.touch()
        bad = [c for c in launcher.run_checks(self.ready_cfg("emulator", EMU="demul", FLYCAST_EXE=str(fly))) if c[0] == "FAIL" and c[3] == "emulator"]
        self.assertIn("Demul", bad[0][1])
        self.assertIn("setup", bad[0][2])

    def test_gdrom_needs_two_images_and_gdemu_one(self):
        out = self.root / "out"
        out.mkdir()
        (out / "halo-dce-v0.3.8-b1.cdi").touch()
        (out / "halo-dce-disc1.cdi").touch()
        self.assertTrue(self.steps(self.ready_cfg("gdemu"))["build"]["ok"])
        steps = self.steps(self.ready_cfg("gdrom"))
        self.assertFalse(steps["build"]["ok"])           # disc 2 is missing
        (out / "halo-dce-disc2.cdi").touch()
        steps = self.steps(self.ready_cfg("gdrom"))
        self.assertTrue(steps["build"]["ok"])
        self.assertIn("halo-dce-disc2.cdi", steps["build"]["detail"])
        self.assertEqual(steps["play"]["title"], "Burn the discs")
        self.assertEqual(self.steps(self.ready_cfg("gdemu"))["play"]["title"], "Copy to GDemu")

    def test_two_disc_build_steps_split_then_write_each_image(self):
        out = self.root / "out"
        steps = launcher.build_steps(self.ready_cfg("gdrom"))
        labels = [label for label, _ in steps]
        self.assertEqual(labels[5:], ["Split the game into disc 1 and disc 2", "Write the disc 1 image", "Write the disc 2 image"])
        self.assertTrue(steps[5][1][1].endswith("stage_discs.py"))
        for n, (_, argv) in enumerate(steps[6:], 1):
            self.assertEqual(argv[4], "-Command")   # -File cannot pass a list to -MakeArgs
            self.assertIn(f"DISC_ASSETS={(launcher.ROOT / 'assets_build' / 'discs' / f'disc{n}').as_posix()}", argv[5])
            self.assertIn(f"CDI_OUT={(out / f'halo-dce-disc{n}.cdi').as_posix()}", argv[5])
            self.assertIn("-SkipProfileBake", argv[5])
        self.assertEqual(len(launcher.build_steps(self.ready_cfg("gdemu"))), 5)   # one image: the existing build

    def gdrom_repo(self):
        """A fake repo with the maps staged and a cfg that passes every precheck; tests then break one thing."""
        kos = self.root / "kos"
        (kos / "lib" / "dreamcast").mkdir(parents=True)
        (kos / "lib" / "dreamcast" / "libkallisti.a").touch()
        repo = self.root / "repo"
        (repo / "assets_build" / "disc" / "a10").mkdir(parents=True)
        (repo / "assets_build" / "disc" / "a10" / "map.bin").touch()
        return repo, self.ready_cfg("gdrom", KOS_BASE=str(kos))

    def test_two_disc_build_needs_the_staged_maps(self):
        repo, cfg = self.gdrom_repo()
        (repo / "assets_build" / "disc" / "a10" / "map.bin").unlink()
        (repo / "assets_build" / "a10").mkdir()
        (repo / "assets_build" / "a10" / "map.bin").touch()   # converted but not staged: stage_discs.py would fail after the long build
        with patch.object(launcher, "ROOT", repo):
            self.assertIn("assets_build/disc/a10/map.bin", launcher.build_problem(cfg))

    def test_two_disc_build_passes_when_everything_is_in_place_and_ignores_other_modes(self):
        repo, cfg = self.gdrom_repo()
        with patch.object(launcher, "ROOT", repo):
            self.assertIsNone(launcher.build_problem(cfg))
            self.assertIsNone(launcher.build_problem({**cfg, "PLAY_MODE": "gdemu"}))

    def test_two_disc_build_never_reuses_the_staged_folders(self):
        repo, cfg = self.gdrom_repo()
        (repo / "assets_build" / "discs" / "disc1").mkdir(parents=True)
        with patch.object(launcher, "ROOT", repo):
            problem = launcher.build_problem(cfg)
        self.assertIn("never deletes", problem)
        self.assertIn("disc1", problem)

    def test_two_disc_build_never_overwrites_an_existing_image(self):
        repo, cfg = self.gdrom_repo()
        (self.root / "out" / "halo-dce-disc2.cdi").touch()
        with patch.object(launcher, "ROOT", repo):
            problem = launcher.build_problem(cfg)
        self.assertIn("halo-dce-disc2.cdi", problem)
        self.assertIn("never overwrites", problem)
        self.assertIn("Rename", problem)

    def test_two_disc_build_refuses_a_space_in_any_path_that_reaches_make(self):
        repo, cfg = self.gdrom_repo()
        with patch.object(launcher, "ROOT", repo):
            self.assertIn("space", launcher.build_problem({**cfg, "DC_OUT": str(self.root / "my out")}))
        spaced = self.root / "my repo"
        (spaced / "assets_build" / "disc" / "a10").mkdir(parents=True)
        (spaced / "assets_build" / "disc" / "a10" / "map.bin").touch()
        with patch.object(launcher, "ROOT", spaced):
            self.assertIn("space", launcher.build_problem(cfg))   # DISC_ASSETS is built from the repo path

    def test_run_without_an_emulator_says_where_the_images_are(self):
        with patch.object(launcher, "load", return_value=self.ready_cfg("gdrom")), patch.object(launcher, "launch_image") as launch:
            code, text = run(launcher.cmd_run, [])
        self.assertEqual(code, 0)
        launch.assert_not_called()
        self.assertIn("halo-dce-disc1.cdi", text)


class InstallConfigTests(Sandbox):
    def test_installing_flycast_never_writes_environment_values_to_the_file(self):
        exe = self.root / "flycast" / "flycast.exe"
        launcher.save({"KEEP": "1"})
        with patch.dict(os.environ, {"HALO_XISO": "/from/env"}), patch.object(launcher, "install_flycast_release", return_value=exe), \
                patch.object(launcher, "offer_flycast_bios"):
            self.assertEqual(launcher.install_flycast({}, lambda _: "1"), exe)
        text = launcher.CFG.read_text()
        self.assertIn(f"FLYCAST_EXE={exe}", text)
        self.assertIn("KEEP=1", text)
        self.assertNotIn("/from/env", text)

    def test_installing_kos_never_writes_environment_values_to_the_file(self):
        with patch.dict(os.environ, {"HALO_XISO": "/from/env"}), \
                patch.dict(launcher.INSTALLERS, {"kos": lambda cfg, ask: {"KOS_BASE": "/kos", "KOS_CC_BASE": "/cc"}}):
            self.assertEqual(launcher.run_installer("kos", {}), 0)
        text = launcher.CFG.read_text()
        self.assertIn("KOS_BASE=/kos", text)
        self.assertNotIn("/from/env", text)

    def test_repos_from_the_window_uses_its_own_questions(self):
        def asked(prompt):
            return "n"
        with patch.object(launcher.subprocess, "call", return_value=0), patch.object(launcher, "offer_missing") as offer, \
                patch.object(launcher.sys.stdin, "isatty", return_value=False):
            run(launcher.cmd_repos, None, asked)
        offer.assert_called_once()
        self.assertIs(offer.call_args.args[1], asked)


class StopTests(unittest.TestCase):
    def test_closing_waits_for_the_worker_and_ends_a_step_it_started_meanwhile(self):
        import threading
        late = StopTests.Proc([])
        state = {"on": False, "proc": StopTests.Proc([])}

        def worker():   # the worker registers the next step after Stop was pressed
            while not state["on"]:
                pass
            state["proc"] = late
        state["thread"] = threading.Thread(target=worker)
        state["thread"].start()
        killed = []
        with patch.object(launcher, "stop_tree", side_effect=killed.append):
            launcher.stop_build_now(state)
        self.assertIs(killed[-1], late)
        self.assertFalse(state["thread"].is_alive())

    class Proc:
        def __init__(self, lines, code=0):
            self.stdout, self._code, self.pid = iter(lines), code, 1

        def wait(self):
            return self._code

        def poll(self):
            return None

    def test_stopping_ends_the_run_and_starts_no_further_step(self):
        flag = {"on": False}
        started = []

        def popen(argv, **kw):
            started.append(argv)
            return StopTests.Proc(["line\n"])
        seen = []

        def emit(text):
            seen.append(text)
            if text == "line\n":
                flag["on"] = True
        code = launcher.run_streaming([("one", ["x"]), ("two", ["y"])], {}, emit, popen, stopped=lambda: flag["on"])
        self.assertEqual(code, launcher.STOPPED)
        self.assertEqual(len(started), 1)
        self.assertIn("stopped by you", "".join(seen))

    def test_a_stop_between_two_steps_kills_the_step_that_just_started(self):
        flag = {"on": False}
        procs = []

        def popen(argv, **kw):
            procs.append(StopTests.Proc(["x\n"]))
            return procs[-1]
        with patch.object(launcher, "stop_tree") as kill:
            code = launcher.run_streaming([("one", ["x"])], {}, lambda _: None, popen,
                                          on_proc=lambda p: flag.update(on=True), stopped=lambda: flag["on"])
        self.assertEqual(code, launcher.STOPPED)
        kill.assert_called_once_with(procs[0])

    def test_the_running_process_is_handed_over_so_it_can_be_stopped(self):
        got = []
        launcher.run_streaming([("one", ["x"])], {}, lambda _: None, lambda *a, **k: StopTests.Proc([]), on_proc=got.append)
        self.assertEqual(len(got), 1)

    def test_stop_tree_kills_the_whole_tree_on_windows_and_ignores_nothing_running(self):
        launcher.stop_tree(None)
        proc = StopTests.Proc([])
        with patch.object(launcher.os, "name", "nt"), patch.object(launcher.subprocess, "run") as run_:
            launcher.stop_tree(proc)
        self.assertEqual(run_.call_args.args[0][:4], ["taskkill", "/F", "/T", "/PID"])
        done = StopTests.Proc([])
        done.poll = lambda: 0
        with patch.object(launcher.subprocess, "run") as run_:
            launcher.stop_tree(done)
        run_.assert_not_called()


class WindowSaveTests(Sandbox):
    def test_an_empty_field_never_erases_a_saved_value(self):
        cfg = launcher.gui_config_to_save({"FLYCAST_EXE": "/fly", "KOS_BASE": "/kos"}, {"FLYCAST_EXE": "", "KOS_BASE": " "}, "", self.root)
        self.assertEqual((cfg["FLYCAST_EXE"], cfg["KOS_BASE"]), ("/fly", "/kos"))

    def test_values_an_installer_saved_replace_empty_and_stale_fields_only(self):
        pushed = launcher.installed_values({"KOS_BASE": "/old", "FLYCAST_EXE": "", "DC_OUT": "/o"},
                                           {"FLYCAST_EXE": "/fly", "KOS_BASE": "/new", "OTHER": "x", "DC_OUT": "/o"},
                                           {"FLYCAST_EXE": "", "KOS_BASE": "/old", "DC_OUT": "/o"})
        self.assertEqual(pushed, {"FLYCAST_EXE": "/fly", "KOS_BASE": "/new"})   # DC_OUT did not change

    def test_a_field_the_user_emptied_clears_the_saved_value_but_an_untouched_one_does_not(self):
        saved = {"DC_EMU": "/demul", "FLYCAST_EXE": "/fly"}
        cfg = launcher.gui_config_to_save(saved, {"DC_EMU": "", "FLYCAST_EXE": ""}, "", self.root, edited={"DC_EMU"})
        self.assertEqual((cfg["DC_EMU"], cfg["FLYCAST_EXE"]), ("", "/fly"))

    def test_a_demul_only_user_keeps_an_empty_emulator_choice(self):
        demul = self.root / "demul.exe"
        demul.touch()
        cfg = launcher.gui_config_to_save({}, {"EMU": "", "DC_EMU": str(demul)}, "", self.root)
        self.assertEqual(cfg["EMU"], "")
        self.assertEqual(launcher.pick_emulator(cfg), "demul")
        self.assertFalse([c for c in launcher.run_checks({**cfg, "PLAY_MODE": "emulator"}) if c[3] == "emulator" and c[0] == "FAIL"])

    def test_the_newest_build_is_not_pinned_but_a_chosen_image_is(self):
        newest = self.root / "halo-dce-v0.3.8-b1.cdi"
        cfg = launcher.gui_config_to_save({"DC_IMAGE": "old.cdi", "KEEP": "1"}, {"HALO_XISO": " \"a\" "}, str(newest), newest)
        self.assertNotIn("DC_IMAGE", cfg)
        self.assertEqual(cfg["HALO_XISO"], "a")
        self.assertEqual(cfg["KEEP"], "1")
        other = self.root / "mine.cdi"
        self.assertEqual(launcher.gui_config_to_save({}, {}, str(other), newest)["DC_IMAGE"], str(other))

    def test_an_unchanged_environment_value_stays_out_of_the_file(self):
        with patch.dict(os.environ, {"KOS_BASE": "/env"}):
            cfg = launcher.gui_config_to_save({"KOS_BASE": "/file"}, {"KOS_BASE": "/env", "DC_OUT": "o"}, "", self.root)
            self.assertEqual(cfg["KOS_BASE"], "/file")
            self.assertEqual(launcher.gui_config_to_save({}, {"KOS_BASE": "/typed"}, "", self.root)["KOS_BASE"], "/typed")


class FilesTests(unittest.TestCase):
    def test_bat_finds_python_and_explains_when_it_is_missing(self):
        bat = (ROOT / "dc-halo.bat").read_text(encoding="utf-8")
        self.assertIn("py -3 -c", bat)       # each candidate is RUN: the Microsoft Store stub is on PATH and fails here
        self.assertIn("python -c", bat)
        self.assertNotIn("where py", bat)    # Python is found by running it, never by `where` (#317: `where winget` only picks the install offer)
        self.assertNotIn("where python", bat)
        self.assertIn("winget install --id Python.Python.3.12", bat)   # #317: no Python 3 -> one winget offer (Python 3.12, her answer)
        self.assertIn("accepts the Python licence (PSF) and the winget source terms", bat)   # Parity: the silent --accept-* flags are named before the Y
        self.assertIn("winget ran, but Python 3.12 is not at", bat)
        self.assertIn("Python 3.12 or newer was not found", bat)
        self.assertEqual(bat.count("sys.exit(sys.version_info < (3, 12))"), 3)   # Junior: 3.12 minimum, the bake and build venv run on it
        self.assertIn("launcher\\launcher.py", bat)
        self.assertIn("%*", bat)

    def test_the_steam_page_is_the_one_purchase_link(self):
        self.assertEqual(launcher.STEAM_MCC_URL, "https://store.steampowered.com/app/976730/Halo_The_Master_Chief_Collection/")
        text = (ROOT / "launcher/launcher.py").read_text(encoding="utf-8")
        self.assertEqual(text.count("STEAM_MCC_URL"), 1)   # the constant only: the window (Cortana's mocks) has no purchase button, the MCC row says "not supported yet", nothing opens the page on its own

    def test_unknown_command_prints_help_and_fails(self):
        with patch.object(launcher.sys, "argv", ["launcher.py", "nonsense"]):
            code, text = run(launcher.main)
        self.assertEqual(code, 2)
        self.assertIn("python launcher/launcher.py status", text)

    def test_help_exits_zero(self):
        with patch.object(launcher.sys, "argv", ["launcher.py", "--help"]):
            self.assertEqual(run(launcher.main)[0], 0)

    def test_window_opens_without_writing_the_config(self):
        try:
            import tkinter
            probe = tkinter.Tk()
            probe.withdraw()   # never a visible window from a test
            probe.destroy()
        except Exception:
            self.skipTest("no display or no tkinter")
        with tempfile.TemporaryDirectory(prefix="launcher window ") as directory:
            cfg = Path(directory) / "config.local"
            with patch.object(launcher, "CFG", cfg), patch.object(launcher, "GUI_HIDDEN", True), patch.object(tkinter.Tk, "mainloop", lambda self: self.destroy()):
                self.assertEqual(launcher.cmd_gui(None), 0)
            self.assertFalse(cfg.exists())


if __name__ == "__main__":
    unittest.main()
