"""Bounded socket owner tests: fake faults plus real local POSIX sockets.

Native discovery fixture provenance is pinned OpenCE's actual C codec. Session
vectors use the separately oracle-tested session codec, not this transport.
These synthetic hosts never establish gameplay, DreamPi or WAN acceptance.
Set OPENCE_TRANSPORT_OUTPUT to retain all compiler/fixture artifacts for review.
"""
import json
import os
from pathlib import Path
import shutil
import socket
import struct
import subprocess
import tempfile
import threading
import unittest

from tests.test_opence_session import settings_record, fragments
from tools.net import opence_session as session
from tests import host_cc

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


def advertisement(nonce, port=5150):
    native = json.loads((ROOT / "tests/fixtures/opence_discovery_fork_v42.json").read_text())
    assert native["opence_revision"] == "899219cc0a14b03bc12f0517a1e9ee4c37158af8"
    data = bytearray.fromhex(native["advertisement_hex"])
    data[3:11] = nonce
    struct.pack_into("<H", data, 55, port)
    struct.pack_into("<H", data, 257, 2)  # bounded two-player host, same native layout
    data[263:279] = bytes(range(16))  # synthetic token; never a captured credential
    return data


def stream():
    return session.frame(4, struct.pack("!Ih", 123, 1)) + b"".join(
        session.frame(6, f) for f in fragments(settings_record()))


class TransportTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not CC:
            raise unittest.SkipTest("needs a POSIX host C compiler")
        root = os.environ.get("OPENCE_TRANSPORT_OUTPUT")
        cls.directory = Path(tempfile.mkdtemp(prefix="opence-transport-", dir=root))
        cls.fixture = cls.directory / "wire-fixture.bin"
        cls.fixture.write_bytes(advertisement(bytes(range(1, 9))) + stream())
        cls.executables = {}

    @classmethod
    def compile(cls, mode="strict"):
        if mode in cls.executables:
            return cls.executables[mode]
        flags = {"strict": [], "fast": ["-ffast-math", "-ffp-contract=fast"],
                 "sanitize": ["-O1", "-g", "-fsanitize=address,undefined", "-fno-omit-frame-pointer"]}[mode]
        exe = cls.directory / (mode + ".exe")
        result = subprocess.run([host_cc.cc_for(flags, CC, posix=True), "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror", *flags,
                                 "-isystem", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), "-I", str(ROOT / "src"), str(ROOT / "src/net/opence_session.c"),
                                 str(ROOT / "src/net/opence_transport.c"), str(ROOT / "src/net/opence_distributed.c"), str(ROOT / "src/net/dce_compact.c"),
                                 str(ROOT / "tests/opence_transport_test.c"), "-lm", "-o", str(exe)],
                                capture_output=True, text=True, timeout=60)
        (cls.directory / (mode + "-compile.log")).write_text(result.stdout + result.stderr)
        if result.returncode:
            raise AssertionError(result.stdout + result.stderr)
        cls.executables[mode] = exe
        return exe

    def test_faults_budgets_partial_writes_and_no_readiness(self):
        host_cc.skip_unless_posix(self, CC)
        for mode in ["strict", "fast", "sanitize"]:
            result = host_cc.run([str(self.compile(mode)), str(self.fixture)],
                                    capture_output=True, text=True, timeout=30)
            (self.directory / (mode + "-run.log")).write_text(result.stdout + result.stderr)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("0 failures", result.stdout)
            print(mode, result.stdout.strip())

    def local_server(self, wrong_source=False):
        errors, requests = [], []
        tcp, udp = socket.socket(), socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        tcp.bind(("127.0.0.1", 0)); port = tcp.getsockname()[1]
        udp.bind(("127.0.0.1", port)); tcp.listen(); tcp.settimeout(4); udp.settimeout(4)

        def recv_frame(peer):
            data = b""
            while len(data) < 2:
                data += peer.recv(2 - len(data))
            size = struct.unpack("!H", data)[0] >> 4
            while len(data) < size:
                block = peer.recv(size - len(data))
                if not block:
                    raise AssertionError("truncated client request")
                data += block
            requests.append(data)
            return data

        def host():
            try:
                search, endpoint = udp.recvfrom(64)
                nonce = search[7:15]
                reply = advertisement(nonce, port)
                with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as unrelated:
                    unrelated.sendto(reply, endpoint)
                if wrong_source:
                    return
                udp.sendto(b"", endpoint)
                udp.sendto(bytes(512), endpoint)
                udp.sendto(reply, endpoint)
                with tcp.accept()[0] as peer:
                    peer.settimeout(4)
                    join = recv_frame(peer)
                    self.assertEqual(join, session.encode_join("DCE C Socket", bytes(range(16))))
                    accepted = session.frame(4, struct.pack("!Ih", 123, 1))
                    for b in accepted:
                        peer.sendall(bytes([b]))
                    self.assertEqual(recv_frame(peer), session.encode_settings_request("DCE C Socket", 1))
                    for payload in fragments(settings_record()):
                        peer.sendall(session.frame(6, payload))
                    self.assertEqual(recv_frame(peer)[-1], 18)  # exit; never PLAYER/READY/LOADED
            except BaseException as exc:
                errors.append(exc)

        worker = threading.Thread(target=host)
        worker.start()
        try:
            result = host_cc.run([str(self.compile()), "--live", "127.0.0.1", str(port)],
                                    capture_output=True, text=True, timeout=15)
        finally:
            worker.join(5); tcp.close(); udp.close()
        self.assertFalse(worker.is_alive())
        if errors:
            raise errors[0]
        return result, requests

    def test_real_posix_sockets_and_native_wire_requests(self):
        host_cc.skip_unless_posix(self, CC)
        result, requests = self.local_server()
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        record = json.loads(result.stdout)
        self.assertEqual((record["accepted"], record["settings"], record["engine"]), (1, 1, 2))
        self.assertEqual((record["precache"], record["loaded_revision"]), (0, 0))
        self.assertEqual([r[-1] for r in requests], [12, 15, 18])
        (self.directory / "posix-loopback.json").write_text(result.stdout)

    def test_wrong_sender_cannot_authorize_tcp_join(self):
        host_cc.skip_unless_posix(self, CC)
        result, requests = self.local_server(wrong_source=True)
        self.assertNotEqual(result.returncode, 0)
        self.assertEqual(requests, [])
        self.assertEqual(json.loads(result.stdout)["accepted"], 0)

    def test_explicit_mp_opt_in_no_hidden_readiness_or_network_lifecycle(self):
        self.assertNotIn("opence_transport", (ROOT / "Makefile").read_text())
        mk = (ROOT / "mk/mp.mk").read_text()
        self.assertIn("MP_OPENCE ?= 0", mk)
        self.assertRegex(mk, r"ifeq \(\$\(MP_OPENCE\),1\)\nMP_ONLY_OBJS \+=[^\n]*opence_transport\.o")
        source = (ROOT / "src/net/opence_transport.c").read_text()
        for forbidden in ["malloc(", "calloc(", "realloc(", "sleep(", "net_init(",
                          "ppp_", "opence_session_load_complete(", "opence_session_precache_complete("]:
            self.assertNotIn(forbidden, source)


if __name__ == "__main__":
    unittest.main()
