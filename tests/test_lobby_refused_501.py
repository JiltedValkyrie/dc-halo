"""#501: a refused public lobby names its cause and still shows the host's game when that is known truthfully."""
import json
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
RULES = "This server's rules are not supported."
MAP = "This server's map is not available."


class LobbyRefused501(unittest.TestCase):
    def test_cause_from_profile(self):
        net = (ROOT / "src/net/menu_net.c").read_text(encoding="utf-8")
        self.assertIn("profile == OPENCE_CONTENT_BAD_RULES ? MENU_NATIVE_RULES : profile == OPENCE_CONTENT_BAD_MAP ? MENU_NATIVE_MAP", net)
        self.assertIn("(engine == 1u || engine == 2u || engine == 5u)", net)   # only plain-count scores, no unverified time unit
        self.assertIn("if (details || refused_info) {", net)
        self.assertIn("engine=%lu", net)                                       # the refused engine names itself in the XPLOBBY row
        self.assertIn("MENU_NATIVE_RULES, MENU_NATIVE_MAP };", (ROOT / "src/menu.h").read_text(encoding="utf-8"))

    def test_draw_and_notes(self):
        d = (ROOT / "src/menu_draw.c").read_text(encoding="utf-8")
        self.assertIn("|| v->reason == MENU_NATIVE_RULES)", d)
        self.assertIn('line = "%s";' % RULES, d)
        self.assertIn('line = "%s";' % MAP, d)
        for note in (RULES, MAP):
            self.assertLessEqual(len(note), 60)

    def test_all_languages(self):
        for lang in ("de", "el", "en", "fr", "it", "ja", "pt", "ru"):
            rows = json.loads((ROOT / f"src/lang_{lang}.json").read_text(encoding="utf-8"))
            text = json.dumps(rows, ensure_ascii=False)
            for note in (RULES, MAP):
                self.assertIn(json.dumps(note)[1:-1], text, lang)


if __name__ == "__main__":
    unittest.main()
