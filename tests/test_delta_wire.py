"""Our legacy-protocol codec (src/net/opence_session.c) against the sizes and numbers of Chupathingy's source (tests/delta_wire_ref.py).

Host test, no network: tests/delta_wire_test.c feeds the real session codec by hand and prints what it builds and takes; this file compares those facts with
the oracle. A mismatch is an interoperability bug (a host would refuse our frame or we its). Synthetic: not a live Chupathingy host.
"""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

from tests import delta_wire_ref as ref
from tests import host_cc

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


@unittest.skipUnless(CC, "needs a host C compiler")
class WireFacts(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        exe = Path(cls.tmp.name) / "delta_wire.exe"
        subprocess.run([host_cc.cc_for([], CC, posix=True), "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror", "-DDCE_MULTIPLAYER=1", "-DDCE_OPENCE=1", "-DDCE_CHUPATHINGY=1",
                        "-isystem", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), "-I", str(ROOT / "src"),
                        str(ROOT / "tests/delta_wire_test.c"), str(ROOT / "src/net/opence_session.c"), "-lm", "-o", str(exe)], check=True, timeout=90)
        out = host_cc.run([str(exe)], capture_output=True, text=True, timeout=60).stdout
        cls.join, cls.record, cls.req, cls.dec, cls.const = {}, {}, {}, {}, {}
        for line in out.splitlines():
            part = line.split()
            if part[0] == "JOIN":
                cls.join[int(part[1])] = (int(part[2]), int(part[3]), int(part[4]))
            elif part[0] == "RECORD":
                cls.record[int(part[1])] = int(part[2])
            elif part[0] == "REQ":
                cls.req[part[1]] = (int(part[2]), int(part[3]))
            elif part[0] == "DEC":
                cls.dec[int(part[1])] = [int(x) for x in part[2:]]
            elif part[0] == "CONST":
                cls.const = {"fragment": int(part[2]), "frame_max": int(part[4])}

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def test_requests_have_chupathingys_kind_and_size(self):
        for name, kind in ref.REQUESTS.items():
            self.assertEqual(self.req[name], (kind, ref.MESSAGES[kind][1]), name)
        self.assertEqual(ref.REQUESTS["exit"], 18)   # packet 18 = _message_client_graceful_game_exit_pregame (network_format.txt), D1's number

    def test_join_request_by_layout(self):
        for version, (record, extra, at) in ref.LAYOUTS.items():
            frame, word_at, zeros = self.join[version]
            self.assertEqual(frame, 4 + 0x70 + extra, f"v{version} join frame")
            self.assertEqual(word_at if word_at >= 0 else None, at, f"v{version} version word")
            # the tail is zeros but for the one big-endian version word (a word 0x002b / 0x002c has one non-zero byte)
            self.assertEqual(zeros, extra - (1 if at is not None else 0), f"v{version} tail zeros")

    def test_our_dce_42_is_the_41_admission_layout(self):
        record, extra, at = ref.OUR_DCE_42
        self.assertEqual(self.join[42][0], 4 + 0x70 + extra)
        self.assertEqual(self.record[42], record)

    def test_settings_record_by_layout(self):
        for version, (record, _extra, _at) in ref.LAYOUTS.items():
            self.assertEqual(self.record[version], record, f"v{version}")

    def test_settings_fragment_size(self):
        self.assertEqual(self.const["fragment"], ref.SETTINGS_FRAGMENT)

    def test_packets_we_check_are_taken_at_exactly_their_wire_size(self):
        for kind in (4, 5, 7, 8, 9, 10):
            self.assertEqual(self.dec[kind], [ref.MESSAGES[kind][1]], f"packet {kind} {ref.MESSAGES[kind][0]}")


class RecordOffsets(unittest.TestCase):
    """The settings record's field places in our codecs (C session and the Python oracle) against Chupathingy's layout."""
    def test_c_session_reads_the_places(self):
        src = (ROOT / "src/net/opence_session.c").read_text(encoding="utf-8")
        at = ref.MAP_RULES_AT
        for text, record in (("h[237]", ref.RECORD_MINIMUM_PLAYERS), ("h[238]", ref.RECORD_MAXIMUM_PLAYERS), ("le16(h + 242)", ref.RECORD_MACHINE_COUNT)):
            self.assertIn(text, src)
            self.assertEqual(int(text.split("[")[-1].rstrip("])") if "[" in text else text.split("+")[-1].strip(" )")), record - at, text)
        self.assertIn(f"#define ENDING_AT {ref.RECORD_ENDING}u", src)

    def test_python_oracle_places(self):
        from tools.net import opence_session as session
        self.assertEqual(session.MACHINE_OFFSET, ref.RECORD_MACHINES)
        self.assertEqual(session.PLAYER_COUNT_OFFSET, ref.RECORD_PLAYER_COUNT)
        self.assertEqual(session.PLAYER_OFFSET, ref.RECORD_PLAYERS)

    def test_dedicated_byte_is_no_chupathingy_value(self):
        """Chupathingy's byte at record 0x10C (= map_rules[236]) is cooperative_flags, bits 0 and 1 only, so 4 never comes from a Chupathingy host. We used to read
        map_rules[236] == 4 as "dedicated" (OpenCE's co-op marker); that clause is dropped (Lead's call): dedicated is the advertisement / list flag only."""
        self.assertEqual(ref.RECORD_COOPERATIVE_FLAGS - ref.MAP_RULES_AT, 236)
        self.assertNotIn(2, ref.COOPERATIVE_FLAG_BITS)
        src = (ROOT / "src/net/opence_session.h").read_text(encoding="utf-8")
        self.assertNotIn("map_rules[236] == 4", src)
        self.assertIn("host_dedicated & 3u", src)

    def test_options_block_is_little_endian_and_time_limit_is_its_first_short(self):
        """C5 (Parity): game_variant_options (record `ending` + 8) is the Xbox's own little-endian layout on the wire. Chupathingy source/networking/network_game_manager.c
        (pin 93e5a61c) swaps `variant_options.time_limit .. vehicle_respawn_time` as shorts ONLY under HALO_BIG_ENDIAN (network_game_byte_swap, to the wire's order), so a
        little-endian host and the wire agree; source/game/game_engine.h struct game_variant_options: `short time_limit` (minutes) is the first member. Our reader is le16 at ending + 8."""
        src = (ROOT / "src/net/opence_content.c").read_text(encoding="utf-8")
        self.assertIn("static uint16_t le16(const uint8_t *p) { return (uint16_t)(p[0] | (unsigned)p[1] << 8); }", src)   # low byte first
        self.assertIn("le16(s->ending + 8) == 5u", src)   # time_limit, minutes, the Quick Slay 5
        self.assertIn("le16(s->ending + 8 + 2) > 3", src)   # friendly_fire, the second short, same reader
        self.assertNotIn("be16(s->ending", src)


if __name__ == "__main__":
    unittest.main()
