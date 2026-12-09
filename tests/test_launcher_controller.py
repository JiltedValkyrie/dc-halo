"""launcher/controller.py: the window's decisions and state, driven with a fake view and a fake `logic` (no Tk, no display, no disk)."""
import importlib.util
import tempfile
import threading
import time
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch

HERE = Path(__file__).resolve().parents[1] / "launcher"   # the launcher folder beside tests/
spec = importlib.util.spec_from_file_location("launcher_controller", HERE / "controller.py")
controller = importlib.util.module_from_spec(spec)
spec.loader.exec_module(controller)


class FakeUI:
    def __init__(self):
        self.calls, self.later, self.answers, self.text, self.picks = [], [], {}, [], {}
        self.status = self.title = None

    def _rec(self, *a):
        self.calls.append(a)

    def say(self, t): self.text.append(t)
    def clear_log(self): self._rec("clear_log"); self.text.clear()
    def set_status(self, t): self.status = t
    def set_title(self, t): self.title = t
    def refresh(self): self._rec("refresh")
    def select_page(self, n): self._rec("page", n)
    def show_log(self, on): self._rec("log", on)
    def after(self, ms, fn): self.later.append((ms, fn))
    def error(self, t, m): self._rec("error", t, m)
    def info(self, t, m): self._rec("info", t, m)
    def warn(self, t, m): self._rec("warn", t, m)
    def close(self): self._rec("close")

    def yes_no(self, t, m):
        self._rec("yes_no", t)
        return self.answers.get(t, True)

    def yes_no_cancel(self, t, m):
        self._rec("yes_no_cancel", t)
        return self.answers.get(t, True)

    def pick(self, kind, key, initial):
        self._rec("pick", kind, key)
        return self.picks.get((kind, key), "")

    def names(self, name):
        return [c for c in self.calls if c[0] == name]


def tempfile_dir():
    return tempfile.TemporaryDirectory()


def make_logic(**over):
    saved = []
    disk = {"HALO_XISO": "ce.iso"}
    def steps_for(c):
        mode = c.get("PLAY_MODE") or "emulator"
        out = [{"id": "disc_ce", "title": "Halo CE disc", "detail": "", "ok": True}, {"id": "mode", "title": "How to play", "detail": "", "ok": True}]
        if mode == "emulator":
            out.append({"id": "emulator", "title": "Emulator", "detail": "", "ok": True})
        return out + [{"id": "build", "title": "Build", "detail": "", "ok": False}, {"id": "play", "title": "Play", "detail": "", "ok": False}]
    steps = []
    L = SimpleNamespace(
        ROOT=HERE, KEYS={"HALO_XISO": "", "EMU": "", "DC_OUT": "", "PLAY_MODE": ""}, EMU_CHOICES=("", "flycast", "demul", "ask"), MODES=("emulator", "gdemu"),
        MODE_NAMES={"emulator": "Emulator", "gdemu": "GDemu"}, CONTENTS=("campaign",), CONTENT_NAMES={"campaign": "Campaign"}, FILE_KEYS={"FLYCAST_EXE"},
        EMULATORS=("flycast", "demul"), STOPPED=130, UPDATE_KEYS=("UPDATE_CHECK", "UPDATE_LAST"), __file__=str(HERE / "launcher.py"),
        load_file=lambda: dict(disk), load=lambda: dict(disk), guess=lambda cfg: {"DC_OUT": "out"},
        flycast_console_on=lambda cfg: cfg.get("FLYCAST_CONSOLE") == "1", flycast_km_on=lambda cfg: cfg.get("FLYCAST_KM") == "1", built_image=lambda cfg: Path("out/halo.cdi"), update_choice=lambda cfg: None,
        gui_config_to_save=lambda file_cfg, now, image, built, edited: {**file_cfg, "edited": ",".join(sorted(edited)), "DC_IMAGE": image},
        save=lambda c: (saved.append(dict(c)), disk.update(c)),
        build_problem=lambda c: "", acquire_build_lock=lambda owner: (True, ""), release_build_lock=lambda: None, prepare_build_env=lambda c, ask, say, run: None,
        run_streaming=lambda steps, env, say, **kw: (say("compiling\n"), 0)[1], build_steps=lambda c: [("x", ["y"])], kos_env=lambda c: {},
        make_recover=lambda c, ask, say: None, stop_build_now=lambda state, wait=3.0: state.update(on=True),
        checklist=steps_for, next_step=lambda s: next((x for x in s if not x["ok"]), None), play_mode=lambda c: c.get("PLAY_MODE") or "emulator",
        build_content=lambda c: "campaign", newest_build=lambda cfg: (Path("out/halo-new.cdi"), "Newest build selected."), image_built=lambda p: "built " + p,
        console_allowed=lambda c: True, installed_values=lambda old, new, fields: {}, offer_missing=lambda c, ask: None, run_installer=lambda name, c, ask: 0,
        COVER_MODES=("emulator", "gdemu"), COVER_REGIONS=("NA", "EU", "JP"), gdmenu_menu_data=lambda folder: Path(folder) / "menu_data" if folder and "GDMENU" in str(folder) else None,
        write_gdemu_cover=lambda cfg, region, md: (True, f"Wrote the {region} cover."),
        cmd_repos=lambda _, ask: None, emulator_exe=lambda c, e: "exe", pick_emulator=lambda c: "flycast", launch_image=lambda c, image, which: SimpleNamespace(poll=lambda: None),
        update_check_due=lambda cfg, now, boot: True, remember_update_values=lambda **v: disk.update({k: str(x) for k, x in v.items()}), check_for_update=lambda: 3,
        failing_requirements=lambda c: [], run_update=lambda before: {"ok": True, "message": "Updated.", "added": []},
        cmd_doctor=lambda _: None, serial_log_dir=lambda cfg: Path(cfg.get("FLYCAST_LOG_DIR") or "logs"),
    )
    for k, v in over.items():
        setattr(L, k, v)
    L.saved, L.disk = saved, disk
    return L


def make(logical=8, **over):
    ui = FakeUI()
    L = make_logic(**over)
    over_logical = logical
    return controller.Controller(L, ui, now=lambda: 1000.0, logical=over_logical, clock=lambda t: "21:40"), ui, L


def finish_build(c, timeout=5.0):
    end = time.time() + timeout
    while c.building and time.time() < end:
        c.pump()
        time.sleep(0.01)
    assert not c.building, "build did not end"


class StartUp(unittest.TestCase):
    def test_values_guess_and_defaults(self):
        c, ui, L = make()
        self.assertEqual(c.values["HALO_XISO"], "ce.iso")
        self.assertEqual(c.values["DC_OUT"], "out")           # a guess fills only an empty key
        self.assertEqual(c.values["EMU"], "")
        self.assertFalse(hasattr(c, "effort"))   # #316: no bake-effort choice, the Cores setting is the only throttle
        self.assertEqual(c.image, str(Path("out/halo.cdi")))
        self.assertFalse(c.console)

    def test_unknown_emulator_value_is_cleared(self):
        c, ui, L = make(load=lambda: {"EMU": "weird"}, load_file=lambda: {})
        self.assertEqual(c.values["EMU"], "")

    def test_saved_image_and_console_win(self):
        c, ui, L = make(load_file=lambda: {"DC_IMAGE": "mine.cdi", "FLYCAST_CONSOLE": "1"})
        self.assertEqual(c.image, "mine.cdi")
        self.assertTrue(c.console)

    def test_km_tick_is_saved_and_shown_on_the_play_page(self):   # #507
        c, ui, L = make(load_file=lambda: {"FLYCAST_KM": "1"})
        self.assertTrue(c.km)
        c, ui, L = make()
        self.assertFalse(c.km)
        self.assertEqual(c.play_model()["km"], {"on": False, "enabled": True})
        c.set_km(True)
        self.assertEqual(L.saved[-1]["FLYCAST_KM"], "1")
        self.assertTrue(c.play_model()["km"]["on"])
        c.set_km(False)
        self.assertEqual(L.saved[-1]["FLYCAST_KM"], "0")

    def test_first_page_and_start_say_the_hint_once(self):
        c, ui, L = make()
        self.assertEqual(c.start(), "setup")
        self.assertEqual(ui.text, [controller.HINT])
        L.checklist = lambda c: [{"id": "play", "title": "Play", "detail": "", "ok": False, "ready": True}]
        L.next_step = lambda s: s[0]
        self.assertEqual(c.first_page(), "play")


class Settings(unittest.TestCase):
    def test_grab_saves_what_was_edited_and_carries_the_update_keys(self):
        c, ui, L = make()
        c.set_value("EMU", "flycast")
        c.console = True
        L.disk["UPDATE_LAST"] = "5"
        c.grab()
        saved = L.saved[-1]
        self.assertEqual(saved["edited"], "EMU")
        self.assertEqual((saved["FLYCAST_CONSOLE"], saved["UPDATE_LAST"]), ("1", "5"))
        self.assertNotIn("BAKE_EFFORT", saved)
        c.grab()
        self.assertEqual(L.saved[-1]["edited"], "")   # saved values are no longer "edited"

    def test_set_setting_saves_and_redraws(self):
        c, ui, L = make()
        c.set_setting("PLAY_MODE", "gdemu")
        self.assertEqual(c.values["PLAY_MODE"], "gdemu")
        self.assertTrue(L.saved)
        self.assertTrue(ui.names("refresh"))

    def test_current_ignores_empty_fields(self):
        c, ui, L = make()
        c.values["HALO_XISO"] = " "
        cur = c.current()
        self.assertEqual(cur["HALO_XISO"], "ce.iso")
        self.assertNotIn("BAKE_EFFORT", cur)

    def test_pick_fills_the_field_only_when_not_cancelled(self):
        c, ui, L = make()
        c.choose("HALO_XISO")
        self.assertEqual(c.values["HALO_XISO"], "ce.iso")
        ui.picks[("disc_folder", "HALO_XISO")] = "D:/disc"
        c.choose("HALO_XISO", True)
        self.assertEqual(c.values["HALO_XISO"], "D:/disc")
        ui.picks[("file", "FLYCAST_EXE")] = "fc.exe"
        L.KEYS["FLYCAST_EXE"] = ""
        c.values["FLYCAST_EXE"] = ""
        c.browse("FLYCAST_EXE")
        self.assertEqual(c.values["FLYCAST_EXE"], "fc.exe")
        ui.picks[("image", None)] = "x.cdi"
        c.browse_image()
        self.assertEqual(c.image, "x.cdi")
        self.assertEqual(ui.status, "Image selected. Ready to play.")


class Models(unittest.TestCase):
    def test_setup_steps_in_the_players_order_with_states(self):
        c, ui, L = make()
        m = c.setup_model()
        ids = [r["id"] for r in m["rows"]]
        self.assertEqual(ids, ["mode", "disc_ce", "emulator", "build", "play"])   # the fake checklist's steps, in the players' order
        self.assertEqual(ids[1], "disc_ce")
        self.assertEqual(m["rows"][1]["state"], "done")
        self.assertEqual(m["rows"][1]["actions"][0]["label"], "Xbox ISO...")
        self.assertFalse(m["rows"][1]["actions"][2]["enabled"])   # MCC (PC): shown, never wired in
        self.assertEqual(m["next_id"], "build")
        self.assertEqual(m["next"], "Next: Build")

    def test_mode_row_offers_the_modes_and_marks_the_chosen_one(self):
        c, ui, L = make()
        c.values["PLAY_MODE"] = "gdemu"
        mode = next(r for r in c.setup_model()["rows"] if r["id"] == "mode")
        self.assertEqual([(o[0], o[1], o[2]) for o in mode["options"]], [("emulator", "Emulator", False), ("gdemu", "GDemu", True)])

    def test_emulator_step_is_skipped_for_gdemu_and_gdrom(self):
        c, ui, L = make()
        c.values["PLAY_MODE"] = "gdemu"
        em = next(r for r in c.setup_model()["rows"] if r["id"] == "emulator")
        self.assertEqual((em["state"], em["detail"]), ("skipped", "Skipped: you play on GDemu."))
        self.assertEqual(em["actions"][0]["label"], "Set one up anyway")

    def test_emulator_and_mode_buttons_mark_the_current_choice(self):
        c, ui, L = make()
        c.values["EMU"] = "demul"
        acts = c.actions_for({"id": "emulator"}, "emulator")
        self.assertEqual([a[0] for a in acts], ["Get Flycast", "Flycast", "Demul *", "Ask me"])
        gd = c.actions_for({"id": "play"}, "gdemu")
        self.assertEqual(gd[0][0], "Open output folder")

    def test_play_page_states(self):
        with tempfile_dir() as d:
            img = Path(d) / "halo-dce-v0.60-b3.cdi"
            c, ui, L = make()
            c.image = str(img)
            m = c.play_model()
            self.assertEqual((m["state"], m["title"], m["button"], m["action"]), ("noimage", "No image yet", "BUILD", "build"))
            img.write_bytes(b"x")
            exe = Path(d) / "flycast.exe"
            exe.write_bytes(b"x")
            L.emulator_exe = lambda cfg, e: None
            m = c.play_model()
            self.assertEqual((m["state"], m["button"]), ("noemu", "OPEN IMAGE FOLDER"))
            self.assertEqual(m["link_page"], "setup")
            L.emulator_exe = lambda cfg, e: exe if e == "flycast" else None
            m = c.play_model()
            self.assertEqual((m["state"], m["emulator"], m["button"], m["title"]), ("ready", "Flycast", "PLAY", "halo-dce-v0.60-b3"))
            self.assertTrue(m["built"].startswith("Built ") and m["enabled"])
            c.building = True
            self.assertFalse(c.play_model()["enabled"])
            c.building = False
            c.values["PLAY_MODE"] = "gdemu"
            m = c.play_model()
            self.assertEqual((m["state"], m["line"], m["button"], m["note"]), ("gdemu", "You play on GDemu.", "OPEN IMAGE FOLDER", "Copy it to your GDemu."))
            c.values["PLAY_MODE"] = "gdrom"
            self.assertEqual(c.play_model()["button"], "OPEN DISC FOLDER")
            self.assertEqual(c.play_model()["note"], "Burn both images to CD-R.")
            c.values["PLAY_MODE"] = "build"
            m = c.play_model()
            self.assertEqual((m["button"], m["note"]), ("OPEN IMAGE FOLDER", "Your image is in the output folder."))
            em = next(r for r in c.setup_model()["rows"] if r["id"] == "emulator")
            self.assertEqual(em["detail"], "Skipped: build only.")

    def test_gdemu_cover_pick_and_write(self):   # F-GDEMU-COVER
        c, ui, L = make()
        self.assertEqual(c.play_model()["cover"]["options"], [("NA", "NA"), ("EU", "EU"), ("JP", "JP")])
        self.assertEqual(c.play_model()["cover"]["selected"], "NA")                    # NA until the player picks another
        c.values["PLAY_MODE"] = "gdrom"
        self.assertNotIn("cover", c.play_model())                                      # GD-ROM and Just build: no openMenu cover
        c.values["PLAY_MODE"] = "gdemu"
        c.set_setting("GDEMU_COVER", "JP")
        self.assertIn("GDEMU_COVER", L.saved[-1]["edited"].split(","))                # the pick is saved to config.local as it changes
        self.assertEqual(c.play_model()["cover"]["selected"], "JP")
        written = []
        L.write_gdemu_cover = lambda cfg, region, md: (written.append((region, md)), (True, "ok"))[1]
        c.write_cover()                                                                # no folder picked: nothing written
        self.assertEqual((ui.names("pick")[-1], written), (("pick", "gdmenu", "GDMENU_DIR"), []))
        ui.picks[("gdmenu", "GDMENU_DIR")] = "D:/Other"
        c.write_cover()                                                                # not the Card Manager: an error, nothing written
        self.assertEqual((ui.names("error")[-1][1], written), ("Cover", []))
        ui.picks[("gdmenu", "GDMENU_DIR")] = "D:/GDMENU"
        ui.answers["Cover"] = False
        c.write_cover()                                                                # the question answered No
        self.assertEqual((L.saved[-1]["GDMENU_DIR"], written), ("D:/GDMENU", []))
        ui.answers["Cover"] = True
        picks = len(ui.names("pick"))
        c.write_cover()                                                                # the saved folder: no second pick
        self.assertEqual(written, [("JP", Path("D:/GDMENU") / "menu_data")])
        self.assertEqual(len(ui.names("pick")), picks)
        self.assertEqual(ui.names("info")[-1], ("info", "Cover", "ok"))
        L.write_gdemu_cover = lambda cfg, region, md: (False, "Cover not written: x")
        c.write_cover()
        self.assertEqual(ui.names("error")[-1], ("error", "Cover", "Cover not written: x"))

    def test_settings_groups_and_the_serial_log_folder(self):
        c, ui, L = make()
        m = c.settings_model()
        self.assertEqual([g["title"] for g in m["groups"]], ["Discs", "Tools", "Emulators", "Output"])
        out = m["groups"][3]["items"]
        self.assertEqual([i["key"] for i in out], ["DC_OUT", "FLYCAST_LOG_DIR"])
        self.assertEqual(out[1]["value"], str(Path("logs")))   # the default the launcher would use
        L.disk["FLYCAST_LOG_DIR"] = "D:/mine"
        c.file_cfg = L.load_file()
        self.assertEqual(c.settings_model()["groups"][3]["items"][1]["value"], "D:/mine")
        self.assertEqual([a[0] for a in m["actions"]], ["Check everything", "Fetch source repos", "Get missing tools"])


class Cores(unittest.TestCase):
    def test_recommendation_without_a_saved_key(self):
        c, ui, L = make(logical=28)
        m = c.cores_model()
        self.assertEqual((m["use"], m["of"], m["recommended"], m["free"]), (24, 28, 24, 4))
        self.assertEqual(m["recommend_text"], "Recommended: 24. Keeps 4 free for you.")
        self.assertEqual(m["hint"], "Fewer cores: a slower build, the PC stays easy to use.")
        c8, _, _ = make(logical=8)
        self.assertEqual(c8.cores_model()["use"], 6)

    def test_a_saved_key_wins_and_buttons_save_at_once(self):
        c, ui, L = make(logical=8)
        c.set_threads(7)
        self.assertEqual(L.disk["BAKE_RESERVE_THREADS"], "1")
        m = c.cores_model()
        self.assertEqual((m["use"], m["can_inc"]), (7, True))
        self.assertEqual(m["hint"], "More cores: a faster build, the PC may feel slow.")
        c.set_threads(99)
        self.assertEqual(c.cores_model()["use"], 8)
        self.assertFalse(c.cores_model()["can_inc"])
        c.set_threads(0)
        self.assertEqual(c.cores_model()["use"], 1)
        self.assertFalse(c.cores_model()["can_dec"])

    def test_a_narrow_affinity_mask_writes_the_reserve_against_the_bake_count(self):
        ui = FakeUI()
        L = make_logic()
        c = controller.Controller(L, ui, now=lambda: 1000.0, logical=16, bake_logical=32, clock=lambda t: "21:40")
        c.set_threads(12)
        self.assertEqual(L.disk["BAKE_RESERVE_THREADS"], "20")   # bake_limits: 32 - 20 = 12, the cores shown
        self.assertEqual(c.cores_model()["use"], 12)

    def test_more_than_64_cores_show_the_budget_note(self):
        c, ui, L = make(logical=96)
        m = c.cores_model()
        self.assertEqual(m["max"], 64)
        self.assertIn("96 logical cores", m["note"])

    def test_a_build_persists_the_shown_cores_and_remembers_them(self):
        c, ui, L = make(logical=28)
        self.assertNotIn("BAKE_RESERVE_THREADS", L.disk)
        c.start_build()
        self.assertEqual(L.disk["BAKE_RESERVE_THREADS"], "4")   # 24 of 28
        finish_build(c)
        self.assertEqual(L.disk["LAST_BUILD_CORES"], "24")
        self.assertEqual(c.last_build_text(), "Last build on this PC: 0 s, 24 cores.")

    def test_a_failed_or_stopped_build_records_nothing(self):
        for code in (2, 130):
            c, ui, L = make(run_streaming=lambda steps, env, say, code=code, **kw: code)
            c.start_build()
            finish_build(c)
            self.assertNotIn("LAST_BUILD_SECONDS", L.disk)
            self.assertIsNone(c.last_build_text())


class Progress(unittest.TestCase):
    def test_step_lines_drive_the_progress_and_the_started_line(self):
        gate = threading.Event()

        def run(steps, env, say, **kw):
            say("\n== Build step 4 of 9: Bake the maps ==\n")
            gate.wait(5)
            return 0
        c, ui, L = make(run_streaming=run, logical=8)
        c.start_build()
        end = time.time() + 5
        while c.progress["step"] != 4 and time.time() < end:
            c.pump()
            time.sleep(0.01)
        m = c.build_model()
        self.assertEqual((m["title"], m["building"], m["button"]), ("Building", True, "BUILD"))
        p = m["progress"]
        self.assertEqual((p["label"], p["step"], p["total"]), ("Bake the maps", 4, 9))
        self.assertEqual(p["text"], "Step 4 of 9   \u00b7   0:00")
        self.assertAlmostEqual(p["fraction"], 3 / 9)
        self.assertEqual(p["started"], "Started 21:40 \u00b7 6 cores")
        self.assertEqual(m["subtitle"], "Campaign.")
        self.assertFalse(m["content"]["enabled"])
        gate.set()
        finish_build(c)
        self.assertNotIn("progress", c.build_model())

    def test_elapsed_formats(self):
        c, ui, L = make()
        c.progress = {"t0": 1000.0 - 727, "step": 1, "total": 2, "label": "x", "cores": 1}
        self.assertEqual(c.elapsed_text(), "12:07")
        c.progress["t0"] = 1000.0 - 3725
        self.assertEqual(c.elapsed_text(), "1:02:05")

    def test_a_failed_step_names_itself_under_the_title_and_opens_the_log(self):
        def run(steps, env, say, **kw):
            say("\n== Build step 4 of 9: Bake the maps ==\n")
            return 2
        c, ui, L = make(run_streaming=run)
        c.start_build()
        finish_build(c)
        self.assertEqual(c.build_error, ("Build stopped at step 4: Bake the maps.", "Read the log below, fix what it names, then build again."))
        self.assertIn(("log", True), ui.calls)
        gate = threading.Event()
        L.run_streaming = lambda steps, env, say, **kw: (gate.wait(5), 0)[1]
        c.start_build()   # a new build clears it
        self.assertIsNone(c.build_error)
        gate.set()
        finish_build(c)


class Build(unittest.TestCase):
    def test_success_selects_the_newest_image(self):
        c, ui, L = make()
        c.start_build()
        finish_build(c)
        self.assertEqual(ui.status, "Newest build selected.")   # use_build's message follows "Build finished."
        self.assertEqual(c.image, str(Path("out/halo-new.cdi")))
        self.assertIn(("page", "build"), ui.calls)
        self.assertIn("compiling\n", ui.text)
        self.assertFalse(c.building)

    def test_status_for_failure_and_stop(self):
        for code, text in ((2, "Build failed (exit 2); see the log below."), (130, "Build stopped.")):
            c, ui, L = make(run_streaming=lambda steps, env, say, code=code, **kw: code)
            c.start_build()
            finish_build(c)
            self.assertEqual(ui.status, text)
            self.assertEqual(c.image, str(Path("out/halo.cdi")))   # a failed or stopped build never swaps the image

    def test_the_build_lock_is_taken_for_the_build_and_given_back(self):   # one build at a time across the launcher and the map editor's bake (tools/build_lock.py)
        events = []
        c, ui, L = make(acquire_build_lock=lambda owner: (events.append(("take", owner)), (True, ""))[1], release_build_lock=lambda: events.append(("give",)),
                        run_streaming=lambda steps, env, say, **kw: (events.append(("run",)), 0)[1])
        c.start_build()
        finish_build(c)
        self.assertEqual([e[0] for e in events], ["take", "run", "give"])

    def test_the_build_page_says_it_bakes_every_map_at_once(self):   # Parity 2026-11-12 (condition 3): the BUILD page, not only the editor's tip
        c, ui, L = make()
        self.assertIn("bakes every map at once", c.build_model()["long"])
        self.assertIn("long time", c.build_model()["long"])

    def test_a_failure_after_the_lock_is_taken_gives_it_back(self):
        events = []
        c, ui, L = make(acquire_build_lock=lambda owner: (events.append("take"), (True, ""))[1], release_build_lock=lambda: events.append("give"))
        def boom(name):
            raise RuntimeError("window gone")
        ui.select_page = boom
        with self.assertRaises(RuntimeError):
            c.start_build()
        self.assertEqual(events, ["take", "give"])
        self.assertFalse(c.building)

    def test_a_build_that_holds_the_lock_elsewhere_is_refused(self):
        ran = []
        c, ui, L = make(acquire_build_lock=lambda owner: (False, "the map editor's bake (pid 7, since 21:40)"), run_streaming=lambda steps, env, say, **kw: (ran.append(1), 0)[1])
        c.start_build()
        self.assertFalse(c.building)
        self.assertEqual(ran, [])
        self.assertEqual(ui.names("info")[0][2], "A build is already running: the map editor's bake (pid 7, since 21:40). Wait for it to finish.")

    def test_a_problem_blocks_and_nothing_runs(self):
        c, ui, L = make(build_problem=lambda c: "Halo 2 disc missing")
        c.start_build()
        self.assertEqual(ui.names("error"), [])   # inline now: under the title, not a dialog
        self.assertEqual(c.build_error, ("Halo 2 disc missing", "Set it in Settings, then build again."))
        self.assertEqual(c.build_model()["error"], c.build_error)
        self.assertFalse(c.building)

    def test_update_running_blocks_a_build(self):
        c, ui, L = make()
        c.updating = True
        c.start_build()
        self.assertEqual(ui.names("info")[0][1], "Halo: DCE")
        self.assertFalse(c.building)

    def test_a_crashing_worker_ends_the_build_and_says_why(self):
        def boom(*a, **k):
            raise OSError("no powershell")
        c, ui, L = make(run_streaming=boom)
        c.start_build()
        finish_build(c)
        self.assertTrue(any("The build could not run: no powershell" in t for t in ui.text))
        self.assertIn("Build failed (exit 1)", ui.status)

    def test_python_setup_failure_never_starts_build_steps(self):
        def fail_setup(*args):
            raise RuntimeError("Build Python setup failed")
        c, ui, L = make(prepare_build_env=fail_setup)
        with unittest.mock.patch.object(L, "build_steps") as steps:
            c.start_build()
            finish_build(c)
        steps.assert_not_called()
        self.assertTrue(any("Build Python setup failed" in t for t in ui.text))
        self.assertIn("Build failed (exit 1)", ui.status)

    def test_worker_questions_become_dialogs_on_the_window_thread(self):
        seen = {}

        def prepare(c, ask, say, run):
            seen["answer"] = ask("Install Python 3.12? [y/N] ")
        c, ui, L = make(prepare_build_env=prepare)
        ui.answers["Halo: DCE"] = False
        c.start_build()
        finish_build(c)
        self.assertEqual(seen["answer"], "n")
        self.assertEqual(ui.names("yes_no")[0], ("yes_no", "Halo: DCE"))

    def test_install_flycast_prompt_maps_to_1_or_2(self):
        c, ui, L = make()
        self.assertEqual(c.ask("Install Flycast? [y/N] "), "1")
        ui.answers["Install Flycast"] = False
        self.assertEqual(c.ask("Install Flycast? [y/N] "), "2")

    def test_stop_asks_first(self):
        c, ui, L = make()
        c.building = True
        ui.answers["Stop the build?"] = False
        c.stop_build()
        self.assertFalse(c.stop["on"])
        ui.answers["Stop the build?"] = True
        c.stop_build()
        self.assertTrue(c.stop["on"])

    def test_close_rules(self):
        c, ui, L = make()
        c.updating = True
        self.assertFalse(c.request_close())
        self.assertNotIn(("close",), ui.calls)
        c.updating, c.building = False, True
        ui.answers["Stop the build?"] = False   # her ask: the X while a build runs asks the same "Stop the build?" (Stop / Keep building)
        self.assertFalse(c.request_close())
        self.assertIn(("yes_no", "Stop the build?"), ui.calls)
        ui.answers["Stop the build?"] = True
        self.assertTrue(c.request_close())
        self.assertTrue(c.stop["on"] and ("close",) in ui.calls)
        c2, ui2, _ = make()
        self.assertTrue(c2.request_close())


class Play(unittest.TestCase):
    def test_launch_remembers_the_process_and_reports_its_end(self):
        proc = SimpleNamespace(code=None, poll=lambda: proc.code)
        c, ui, L = make(launch_image=lambda cfg, image, which: proc)
        c.launch()
        self.assertEqual(ui.status, "Game started in Flycast.")
        self.assertTrue(c.playing())
        c.launch()   # one emulator at a time
        self.assertEqual(len(ui.names("error")), 0)
        proc.code = 3
        ui.later.pop()[1]()
        self.assertEqual(ui.status, "Flycast exited (3). Check its BIOS/plugin settings.")
        self.assertFalse(c.playing())

    def test_ask_mode_offers_the_two_emulators(self):
        used = []
        c, ui, L = make(load=lambda: {"EMU": "ask"}, load_file=lambda: {}, launch_image=lambda cfg, image, which: (used.append(which), SimpleNamespace(poll=lambda: 0))[1])
        c.values["EMU"] = "ask"
        ui.answers["Which emulator?"] = False
        c.launch()
        self.assertEqual(used, ["demul"])
        ui.answers["Which emulator?"] = None
        c.launch()
        self.assertEqual(used, ["demul"])   # cancelled: nothing started

    def test_missing_emulator_offers_the_installer(self):
        def nothing(cfg, image, which):
            raise OSError("Flycast not found")
        got = []
        c, ui, L = make(launch_image=nothing, offer_missing=lambda c, ask: got.append(1))
        c.launch()
        self.assertEqual(ui.names("error")[0][1], "Cannot start the game")
        self.assertEqual(got, [1])
        self.assertEqual(ui.status, "Could not start the game.")

    def test_no_launch_while_a_build_runs(self):
        c, ui, L = make(launch_image=lambda *a: 1 / 0)
        c.building = True
        c.launch()
        self.assertEqual(ui.calls, [])

    def test_built_text_strips_quotes(self):
        c, ui, L = make()
        c.image = '"x.cdi" '
        self.assertEqual(c.built_text(), "Image built x.cdi")


class Updates(unittest.TestCase):
    def wait(self, ui):
        end = time.time() + 5
        while ui.later and time.time() < end:
            ui.later.pop(0)[1]()
            time.sleep(0.01)

    def test_check_shows_a_badge_and_title(self):
        c, ui, L = make()
        c.check_now(True)
        self.wait(ui)
        self.assertEqual(c.badge, "Update available: 3 new changes")
        self.assertEqual(ui.title, "Halo: DCE launcher - update available")
        self.assertFalse(c.checking)
        self.assertEqual(L.disk["UPDATE_LAST"], "1000")

    def test_check_is_quiet_without_a_network_and_not_due(self):
        c, ui, L = make(check_for_update=lambda: None)
        c.check_now(True)
        self.wait(ui)
        self.assertEqual(c.badge, "")
        c2, ui2, L2 = make(update_check_due=lambda cfg, now, boot: False)
        c2.check_now()
        self.assertEqual(ui2.later, [])

    def test_auto_update_question_is_asked_once(self):
        c, ui, L = make()
        ui.answers["Halo: DCE"] = False
        c.ask_auto_update_once()
        self.assertFalse(c.auto_update)
        self.assertEqual(L.disk["UPDATE_CHECK"], "no")
        c2, ui2, L2 = make(update_choice=lambda cfg: True)
        c2.ask_auto_update_once()
        self.assertEqual(ui2.names("yes_no"), [])

    def test_update_now_flow_and_restart(self):
        gate = threading.Event()
        c, ui, L = make(run_update=lambda before: (gate.wait(5), {"ok": True, "message": "Updated 4 files.", "added": [{"message": "FFmpeg", "fix": "install it"}]})[1])
        with patch.object(controller.subprocess, "Popen") as popen:
            c.update_now()
            self.assertTrue(c.updating)
            gate.set()
            self.wait(ui)
            self.assertFalse(c.updating)
            popen.assert_called_once()
        self.assertIn(("close",), ui.calls)
        yes_no = ui.names("yes_no")
        self.assertEqual([y[1] for y in yes_no], ["Update now", "Update"])

    def test_update_failure_and_already_current(self):
        c, ui, L = make(run_update=lambda before: {"ok": False, "message": "Not a clean fast-forward."})
        c.update_now()
        self.wait(ui)
        self.assertEqual(ui.names("warn")[0][1:], ("Update", "Not a clean fast-forward."))
        c2, ui2, L2 = make(run_update=lambda before: {"ok": True, "message": "Already up to date."})
        c2.update_now()
        self.wait(ui2)
        self.assertEqual(ui2.names("info")[0][1], "Update")

    def test_update_refused_while_building_or_declined(self):
        c, ui, L = make()
        c.building = True
        c.update_now()
        self.assertFalse(c.updating)
        c.building = False
        ui.answers["Update now"] = False
        c.update_now()
        self.assertFalse(c.updating)



class VersionLabel(unittest.TestCase):
    def test_spelled_as_the_percent_and_blank_when_missing(self):
        with tempfile_dir() as d:
            h = Path(d) / "version.h"
            h.write_text("#define HALO_VERSION_MAJOR 0\n#define HALO_VERSION_MINOR 6\n#define HALO_VERSION_PATCH 2\n", encoding="utf-8")
            self.assertEqual(controller.version_label(h), "v0.62")
            h.write_text("#define HALO_VERSION_MAJOR 0\n", encoding="utf-8")
            self.assertEqual(controller.version_label(h), "")
            self.assertEqual(controller.version_label(Path(d) / "none.h"), "")


if __name__ == "__main__":
    unittest.main()
