"""The CD-R option warns that it is for testing only and does not work yet, and points at Flycast."""
import sys
import unittest
from pathlib import Path
from types import SimpleNamespace

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "launcher"))
import controller  # noqa: E402
import launcher  # noqa: E402


class CdrWarning(unittest.TestCase):
    def test_the_warning_says_testing_only_not_working_and_flycast(self):
        text = launcher.GDROM_WARNING.lower()
        for word in ("testing only", "does not work yet", "flycast"):
            self.assertIn(word, text)

    def test_the_menu_line_of_the_cdr_option_carries_it(self):
        self.assertIn("Flycast", launcher.MODE_TEXT["gdrom"])
        self.assertNotIn("Flycast", launcher.MODE_TEXT["emulator"])

    def test_choosing_cdr_at_the_question_prints_it_and_no_other_mode_does(self):
        for answer, shown in (("3", True), ("gdrom", True), ("1", False), ("2", False), ("4", False), ("", False)):
            said = []
            picked = launcher.choose_mode({}, lambda _q, a=answer: a, said.append)
            with self.subTest(answer=answer):
                self.assertEqual(said, [launcher.GDROM_WARNING] if shown else [])
                self.assertEqual(picked == "gdrom", shown)

    def test_a_saved_cdr_choice_with_enter_still_warns(self):
        said = []
        launcher.choose_mode({"PLAY_MODE": "gdrom"}, lambda _q: "", said.append)
        self.assertEqual(said, [launcher.GDROM_WARNING])

    def test_a_cdr_build_starts_its_log_with_the_warning(self):
        self.assertEqual(launcher.cdr_notice({"PLAY_MODE": "gdrom"}), launcher.GDROM_WARNING + "\n")
        for mode in ("emulator", "gdemu", "build", ""):
            self.assertEqual(launcher.cdr_notice({"PLAY_MODE": mode}), "")

    def test_the_window_pops_it_up_once_when_cdr_is_picked(self):
        shown = []
        ui = SimpleNamespace(refresh=lambda: None, info=lambda title, text: shown.append(text))
        window = SimpleNamespace(values={"PLAY_MODE": "emulator"}, grab=lambda: None, ui=ui, L=launcher)
        controller.Controller.set_setting(window, "PLAY_MODE", "gdrom")
        controller.Controller.set_setting(window, "PLAY_MODE", "gdrom")   # the same radio again: no second pop-up
        controller.Controller.set_setting(window, "PLAY_MODE", "emulator")
        controller.Controller.set_setting(window, "DC_OUT", "x")
        self.assertEqual(shown, [launcher.GDROM_WARNING])


if __name__ == "__main__":
    unittest.main()
