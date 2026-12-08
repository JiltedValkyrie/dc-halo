"""F-MP-JOIN-REASONS-L8: the JOIN page's reason for a refused join, by Chupathingy's codes and sentences.

Codes: Chupathingy source/networking/network_game_protocol.h (0 too old .. 6 blacklisted, 7 a name refused) and port/linux/game/network_client_manager.c
network_game_client_opence_refusal (8..13). Sentences: port/linux/include/halo_join_reasons.h (pin 69d7c1f3). The 2, 6, 7 and unknown codes stay the
generic "refused" (no sentence of their own in Chupathingy's header). Host test, synthetic: no boot, no host.
"""
import json
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

from tests import host_cc

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))
EXPECT = {0: "VERSION", 1: "VERSION", 2: "REJECTED", 3: "PASSWORD", 4: "FULL", 5: "NOT_OPEN", 6: "REJECTED", 7: "REJECTED", 8: "NO_VPN", 9: "NO_VPN",
          10: "DISCORD", 11: "DISCORD", 12: "DISCORD", 13: "ADDRESS_FULL", 14: "REJECTED", 20: "REJECTED", 255: "REJECTED", 65535: "REJECTED"}
# reason -> the sentence menu_draw.c shows on the JOIN page (Chupathingy's halo_join_reasons.h; the Discord one without the host's "with OpenCE": no engine name in a note)
SENTENCES = {"MENU_NATIVE_PASSWORD": "Password needed.", "MENU_NATIVE_FULL": "Game is full.", "MENU_NATIVE_NOT_OPEN": "Not taking players right now.",
             "MENU_NATIVE_NO_VPN": "This server doesn't allow VPNs.", "MENU_NATIVE_DISCORD": "This server only lets in players who link a Discord account.",
             "MENU_NATIVE_ADDRESS_FULL": "Too many players from your address."}
LANGS = ("de", "el", "fr", "it", "ja", "pt", "ru")


@unittest.skipUnless(CC, "needs a host C compiler")
class JoinReasons(unittest.TestCase):
    def test_every_code(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "join_reasons.exe"
            subprocess.run([host_cc.cc_for([], CC, posix=True), "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror", "-DDCE_MULTIPLAYER=1", "-DDCE_OPENCE=1",
                            "-I", str(ROOT / "src"), "-isystem", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/join_reasons_test.c"), "-o", str(exe)], check=True, timeout=60)
            out = host_cc.run([str(exe)], capture_output=True, text=True, timeout=20).stdout
        got = {int(p[1]): p[2] for p in (line.split() for line in out.splitlines()) if p[0] == "CODE"}
        for code, reason in EXPECT.items():
            self.assertEqual(got.get(code), reason, f"code {code}")

    def test_sentences_are_in_the_page(self):
        draw = (ROOT / "src/menu_draw.c").read_text(encoding="utf-8")
        for reason, text in SENTENCES.items():
            self.assertIn(f'v->reason == {reason} ? "{text}"', draw, reason)

    def test_menu_net_uses_the_table(self):
        """src/net/menu_net.c (Senior, 2026-12-03) reads join_reason_native(native->rejection) instead of its own 0/1 and 8/9 test."""
        net = (ROOT / "src/net/menu_net.c").read_text(encoding="utf-8")
        self.assertIn("join_reason_native(native->rejection)", net)
        self.assertIn('#include "join_reasons.h"', net)

    def test_each_refusal_logs_and_codes_past_255_stay_generic(self):
        """L8 gaps (Senior read, 2026-12-03): the XPFAIL row prints again for another refusal code (its once-guard keys the code too), and the
        int16 code is clamped at the lobby copy, so 256 never reads as 0 (VERSION) nor 259 as 3 (PASSWORD)."""
        net = (ROOT / "src/net/menu_net.c").read_text(encoding="utf-8")
        self.assertIn("native->failure << 8 | native->rejection", net)
        lobby = (ROOT / "src/net/opence_lobby.c").read_text(encoding="utf-8")
        self.assertNotIn("l->rejection = (uint8_t)l->session.rejection_reason;", lobby)
        self.assertEqual(lobby.count("l->session.rejection_reason > 255 ? 255"), 4)

    def test_language_rows(self):
        en = {r["text"] for r in json.loads((ROOT / "src/lang_en.json").read_text(encoding="utf-8"))["strings"]}
        for text in list(SENTENCES.values()):
            self.assertIn(text, en)
        for lang in LANGS:
            rows = {r["text"]: r.get("tr") for r in json.loads((ROOT / f"src/lang_{lang}.json").read_text(encoding="utf-8"))["strings"]}
            for text in SENTENCES.values():
                self.assertTrue(rows.get(text), f"{lang}: {text}")


if __name__ == "__main__":
    unittest.main()
