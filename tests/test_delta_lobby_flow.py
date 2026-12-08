"""Chupathingy lobby flow against our real session + transport, with a scripted host (no network).

Spec: docs/archive/multiplayer/DELTA_SPEC_PIN.md. The lobby itself is the legacy TCP protocol (packets 4, 6, 7, 8, 17, 18); Delta adds the advertisement
tag and Delta Peer (UDP 5160, not built yet: the golden vectors below are the oracle it will be compared with). Every row is one line of the audit
(Junior's delta_gaps GAPS.md, in his scratch folder). KNOWN_GAPS rows are spec behaviour we do not have yet: expectedFailure, so a fix turns the row green and the
decorator comes off (an unexpected success is reported). Synthetic host: not a live Chupathingy server, not a boot.
"""
import os
import shutil
import struct
import subprocess
import tempfile
import unittest
from pathlib import Path

from tests import delta_peer_ref as peer
from tests import host_cc
from tests.test_opence_session import settings_record, fragments
from tests.test_opence_transport import advertisement
from tools.net import opence_session as session

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))

# row id -> audit row (GAPS.md). Remove a row here when its fix lands.
KNOWN_GAPS = {
    "B1-layout2-is-not-a-wire": "B1: a layout 2 tag (another project) is read as Chupathingy's 42",
    "B1-project-1-is-no-tag": "B1: a layout 2 tag with project 0 or 1 is taken",
    "B1-bad-wire-is-no-tag": "B1: layout 1 tag letters / numbers are not checked",
    "B1-oldest-newer-than-own-is-no-tag": "B1: oldest compatible wire newer than the host's own is not checked",
}
ROWS = [
    "B1-golden-tag-44", "B1-layout2-is-not-a-wire", "B1-project-1-is-no-tag", "B1-bad-wire-is-no-tag", "B1-oldest-newer-than-own-is-no-tag",
    "B1-good-layout1-at-42", "C1-settings-13200-in-lobby", "C7-countdown-read", "C7-countdown-updates", "C7-countdown-none-clears", "C11-same-record-keeps-state",
    "C11-changed-record-revokes", "C14-countdown-while-loading-ignored", "C7-begin-clears-countdown", "D1-exit-request-written", "D1-close-sends-exit", "D1-leave-before-join-writes-nothing", "D1-leave-waits-for-pending-write", "D1-pending-write-then-exit",
    "E2-start-refused-on-dedicated", "E2-start-sent-to-player-host", "C10-start-each-press", "E2-rules-byte-4-is-not-dedicated",
]


def delta_record(players):
    """A 13,200 byte Delta settings record (peer.md / opence_session.h): the 13,136 B one plus 64 bytes nothing here reads."""
    raw = bytearray(settings_record(machine=1, with_player=True)) + bytes(64)
    if players == 2:
        base = session.PLAYER_OFFSET + 32
        struct.pack_into("<h", raw, session.PLAYER_COUNT_OFFSET, 2)
        raw[base:base + 8] = "Host".encode("utf-16-le")
        raw[base + 28:base + 32] = bytes([0, 0, 0, 1])   # machine 0, slot 1
    return bytes(raw)


def stream(record):
    return b"".join(session.frame(6, f) for f in fragments(record))


def build(cls, flags=()):
    cls.tmp = tempfile.TemporaryDirectory()
    d = Path(cls.tmp.name)
    nonce = bytes(range(1, 9))
    (d / "ad.bin").write_bytes(bytes(advertisement(nonce)))
    (d / "accept.bin").write_bytes(session.frame(4, struct.pack("!Ih", 123, 1)))
    (d / "settings44.bin").write_bytes(stream(delta_record(1)))
    (d / "settings44_two.bin").write_bytes(stream(delta_record(2)))
    (d / "countdown8.bin").write_bytes(session.frame(7, struct.pack("!h", 8)))
    (d / "countdown7.bin").write_bytes(session.frame(7, struct.pack("!h", 7)))
    (d / "countdown_none.bin").write_bytes(session.frame(7, struct.pack("!h", -1)))
    (d / "begin.bin").write_bytes(session.frame(8, struct.pack("!h", 0)))
    (d / "golden_advert_tag.bin").write_bytes(peer.GOLDEN["advert_tag"])
    (d / "golden_advert_project.bin").write_bytes(peer.GOLDEN["advert_project"])
    exe = d / "delta_lobby_flow.exe"
    result = subprocess.run([host_cc.cc_for([], CC, posix=True), "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror", *flags,
                             "-isystem", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), "-I", str(ROOT / "src"),
                             str(ROOT / "src/net/opence_session.c"), str(ROOT / "src/net/opence_transport.c"),
                             str(ROOT / "src/net/opence_distributed.c"), str(ROOT / "src/net/dce_compact.c"),
                             str(ROOT / "tests/delta_lobby_flow_test.c"), "-lm", "-o", str(exe)],
                            capture_output=True, text=True, timeout=90)
    if result.returncode:
        raise AssertionError(result.stdout + result.stderr)
    run = host_cc.run([str(exe), str(d)], capture_output=True, text=True, timeout=60)
    cls.output = run.stdout
    cls.returncode = run.returncode
    cls.stderr = run.stderr
    cls.rows = {}
    cls.vectors = {}
    for line in run.stdout.splitlines():
        part = line.split(" ", 3)
        if part[0] == "ROW" and len(part) >= 3:
            cls.rows[part[1]] = part[2]
        elif part[0] == "VEC":
            cls.vectors[part[1]] = part[2]


class SpecVectors(unittest.TestCase):
    """The spec's golden packets, checked against the reference codec (the oracle the C Delta Peer will be compared with)."""

    def test_headers(self):
        for name in ("hello_port", "welcome", "roster", "bye"):
            major, kind, length, sess = peer.parse_header(peer.GOLDEN[name])
            self.assertEqual((major, sess), (1, peer.SESSION), name)
            self.assertEqual(length, len(peer.GOLDEN[name]) - 12, name)
        self.assertEqual(peer.parse_header(peer.GOLDEN["legacy_major2"])[:2], (2, peer.T_LEGACY))   # LEGACY is answered in the asker's major
        self.assertEqual([len(peer.GOLDEN[n]) for n in ("hello_port", "welcome", "roster")], [48, 52, 96])   # peer.md Examples

    def test_hello_is_built_from_its_fields(self):
        built = peer.hello(0x1, 44, 2, "n64-port 0.1", 0xFFFFFFFF, bytes.fromhex("1101000008100300"))
        self.assertEqual(built, peer.GOLDEN["hello_port"])

    def test_malformed_headers_refused(self):
        good = peer.GOLDEN["hello_port"]
        self.assertIsNone(peer.parse_header(good[:11]))
        self.assertIsNone(peer.parse_header(b"XP" + good[2:]))
        self.assertIsNone(peer.parse_header(good + b"\0"))                       # length is the size less 12, exactly
        self.assertIsNone(peer.parse_header(good[:8] + bytes(4) + good[12:]))    # session never 0
        self.assertIsNone(peer.parse_header(good[:6] + b"\1\0" + good[8:]))      # reserved is 0

    def test_advertisement_tags(self):
        self.assertEqual(peer.advert_tag(peer.GOLDEN["advert_tag"]), ("wire", 44, "b", 28, "a"))
        self.assertEqual(peer.advert_tag(peer.GOLDEN["advert_project"]), ("project", 2, 3))
        self.assertEqual(peer.advert_check(peer.GOLDEN["advert_tag"]), 0x9E)
        bad = bytearray(peer.GOLDEN["advert_tag"]); bad[25] ^= 1
        self.assertIsNone(peer.advert_tag(bytes(bad)))
        no_dl = bytearray(peer.GOLDEN["advert_tag"]); no_dl[17] = 0
        self.assertIsNone(peer.advert_tag(bytes(no_dl)))


@unittest.skipUnless(CC, "needs a host C compiler")
class LobbyFlow(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        build(cls)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def test_harness_ran(self):
        self.assertEqual(self.returncode, 0, self.output + self.stderr)
        self.assertIn("delta_lobby_flow: 0 failures", self.output)
        self.assertEqual(sorted(self.rows), sorted(ROWS))

    def test_exit_frame_is_packet_18(self):
        self.assertEqual(bytes.fromhex(self.vectors["exit"]), session.frame(18, bytes(4)))


class AdvertRow(unittest.TestCase):
    """The XPADVERT row (a[92] and the version, once per adopted advertisement; SERIAL_VERBOSE: PARITYTEST images): E2's input is in the log."""
    @classmethod
    def setUpClass(cls):
        build(cls, ("-DSERIAL_VERBOSE=1",))

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def test_row_prints_flags_and_version(self):
        rows = [l for l in self.output.splitlines() if l.startswith("XPADVERT ")]
        self.assertTrue(rows, self.output[-400:])
        self.assertIn("XPADVERT version=44 flags=0x05 tagged=1 delta=1 dedicated=1", rows)   # the E2 dedicated case: flag 0x04 from version 39 on
        self.assertIn("XPADVERT version=44 flags=0x01 tagged=1 delta=1 dedicated=0", rows)   # a player host


def make(row):
    def test(self):
        self.assertEqual(self.rows.get(row), "PASS", KNOWN_GAPS.get(row, row))
    test.__name__ = "test_row_" + row.replace("-", "_")
    return unittest.expectedFailure(test) if row in KNOWN_GAPS else test


for _row in ROWS:
    _t = make(_row)
    setattr(LobbyFlow, _t.__name__, _t)

if __name__ == "__main__":
    unittest.main()
