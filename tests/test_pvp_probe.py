"""Real loopback UDP, separate host/guest processes, actual net_proto.h.

No game data, WSL, emulator or hardware. Run with a C compiler on PATH:
python -m unittest tests.test_pvp_probe
"""
import json
import os
from pathlib import Path
import queue
import shutil
import socket
import subprocess
import sys
import tempfile
import threading
import unittest

from tools.net import pvp_probe as probe


class PvpUdpProbe(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            raise RuntimeError("PvP spike requires a host C compiler; no skipped proof")
        cls.temp = tempfile.TemporaryDirectory(prefix="pvp-udp-")
        cls.addClassCleanup(cls.temp.cleanup)
        cls.library = probe.build_bridge(cc, Path(cls.temp.name))

    def command(self, role, *args):
        return [sys.executable, str(Path(probe.__file__)), role,
                "--library", str(self.library), *map(str, args)]

    def start_host(self, sessions=1):
        process = subprocess.Popen(self.command("host", "--sessions", sessions, "--timeout", 8),
                                   stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        self.addCleanup(self.stop, process)
        ready = queue.Queue()
        thread = threading.Thread(target=lambda: ready.put(process.stdout.readline()), daemon=True)
        thread.start()
        line = ready.get(timeout=5)
        message = json.loads(line)
        self.assertEqual(message["event"], "ready")
        self.assertEqual(message["packet_cap"], 323)
        return process, message["port"]

    @staticmethod
    def stop(process):
        if process.poll() is None:
            process.terminate()
        process.communicate(timeout=5)

    def guest(self, port, *args):
        run = subprocess.run(self.command("guest", "--peer-port", port, "--timeout", 3, *args),
                             capture_output=True, text=True, timeout=5)
        events = [json.loads(line) for line in run.stdout.splitlines()]
        self.assertTrue(events, run.stderr)
        return run.returncode, events[-1]

    def finish_host(self, host, sessions=1):
        out, err = host.communicate(timeout=5)
        self.assertEqual(host.returncode, 0, out + err)
        events = [json.loads(line) for line in out.splitlines()]
        self.assertEqual(events[-1]["event"], "passed")
        self.assertEqual(events[-1]["sessions"], sessions)

    def test_two_process_data_and_rejoin(self):
        host, port = self.start_host(sessions=2)
        for _ in range(2):
            code, result = self.guest(port)
            self.assertEqual(code, 0, result)
            self.assertEqual(result["evidence"], "host_udp_transport_only")
        self.finish_host(host, 2)

    def test_wrong_build_refused_then_valid_guest_joins(self):
        host, port = self.start_host()
        code, result = self.guest(port, "--build", probe.BUILD + 1)
        self.assertEqual((code, result), (3, {"event": "refused", "reason": probe.BUILD_REASON}))
        self.assertEqual(self.guest(port)[0], 0)
        self.finish_host(host)

    def test_map_mismatch_leaves_then_valid_guest_joins(self):
        host, port = self.start_host()
        code, result = self.guest(port, "--map-crc", probe.MAP_CRC + 1)
        self.assertEqual((code, result), (3, {"event": "refused", "reason": probe.MAP_REASON}))
        self.assertEqual(self.guest(port)[0], 0)
        self.finish_host(host)

    def test_foreign_and_oversized_packets_do_not_join_or_poison_host(self):
        host, port = self.start_host()
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sender:
            for payload in (b"", b"not-DCE-v1", b"DN" + bytes(500)):
                sender.sendto(payload, ("127.0.0.1", port))
        code, result = self.guest(port)
        self.assertEqual(code, 0, result)
        self.finish_host(host)

    def test_silent_peer_fails_bounded_deadline(self):
        # Reserve a silent bound peer so a different process cannot take its port.
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as peer:
            peer.bind(("127.0.0.1", 0))
            code, result = self.guest(peer.getsockname()[1], "--timeout", 0.2)
        self.assertEqual(code, 1)
        self.assertEqual(result["reason"], "probe_deadline")


if __name__ == "__main__":
    unittest.main()
