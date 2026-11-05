"""N players on a PC: real lobby, session, SNAP, RULES and INPUT over real UDP, direct and through the real relay process.
Pure rules and the lobby's mock paths: net_limits_test.c, net_players_test.c. No level, no console: positions are stand-ins (tools/net_pc/net_match_sim.c)."""
import json
import os
import random
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import time
import unittest
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))
SH4ZAM = Path(os.environ.get("SH4ZAM", str(ROOT / "third_party/sh4zam"))) / "include"
FLAGS = ["-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(SH4ZAM)]
KEY = "c" * 40


def free_udp():
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def free_tcp():
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


class PureRules(unittest.TestCase):
    def run_c(self, test, tag, sources=(), link=("-lm",)):
        if not CC:
            self.skipTest("needs a host compiler")
        for extra in ([], ["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"]):
            with tempfile.TemporaryDirectory() as tmp:
                exe = Path(tmp) / "t.exe"
                subprocess.run([CC, *FLAGS, *extra, str(ROOT / "tests" / test), *map(str, sources), *link, "-o", str(exe)], check=True)
                run = subprocess.run([str(exe)], capture_output=True, text=True, timeout=60)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn(f"{tag}: 0 failures", run.stdout)

    def test_limits(self):
        self.run_c("net_limits_test.c", "net_limits")

    def test_lobby_of_n(self):
        self.run_c("net_players_test.c", "net_players")


class Match(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not CC:
            raise unittest.SkipTest("needs a host compiler")
        cls.temp = tempfile.TemporaryDirectory(prefix="net-match-")
        cls.addClassCleanup(cls.temp.cleanup)
        cls.exe = Path(cls.temp.name) / "net_match_sim.exe"
        libs = ["-lws2_32", "-lwinmm"] if os.name == "nt" else ["-lm"]
        subprocess.run([CC, *FLAGS, str(ROOT / "tools/net_pc/net_match_sim.c"), str(ROOT / "tools/net_pc/net_udp_pc.c"), *libs, "-o", str(cls.exe)], check=True)

    def console(self, offset, *args, loss=0):
        env = dict(os.environ, NET_PC_PORT_OFFSET=str(offset), NET_DEMO_LOSS=str(loss))
        return subprocess.Popen([str(self.exe), *map(str, args)], env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)

    def finish(self, procs, limit=60):
        out, deadline = [], time.monotonic() + limit
        try:
            for p in procs:
                out.append(p.communicate(timeout=max(1, deadline - time.monotonic()))[0])
        finally:
            for p in procs:
                if p.poll() is None:
                    p.kill()
                    p.communicate()
        for text in out:
            print(text.rstrip())
        return [p.returncode for p in procs], out

    def direct(self, humans, bots, seconds, loss=0, quit_slot=None):
        base = random.randrange(20000, 50000)
        gone = 0 if quit_slot is None else 1
        procs = [self.console(base, "host", humans, bots, seconds, gone, loss=loss)]
        host_port = 5150 + base
        for k in range(1, humans):
            time.sleep(.05)   # join order is slot order only by luck on one machine; the sim reads its slot from the roster
            quit_after = max(1, seconds // 2) if k == quit_slot else 0
            procs.append(self.console(base + 10 * k, "join", "127.0.0.1", host_port, f"G{k}", seconds, quit_after, loss=loss))
        return self.finish(procs)

    def test_four_consoles_four_bots_direct(self):
        codes, out = self.direct(4, 4, 6)
        self.assertEqual(codes, [0, 0, 0, 0], out)
        self.assertIn("START with 4 humans, 4 bots, capacity 4", out[0])
        self.assertEqual(sorted(re.search(r"slot (\d) of", text).group(1) for text in out[1:]), ["1", "2", "3"])

    def test_two_consoles_no_bots_direct(self):
        codes, out = self.direct(2, 0, 3)
        self.assertEqual(codes, [0, 0], out)

    def test_loss_five_percent(self):
        codes, out = self.direct(3, 2, 6, loss=5)
        self.assertEqual(codes, [0, 0, 0], out)

    def test_guest_leaves_others_play_on(self):
        codes, out = self.direct(4, 1, 6, quit_slot=2)
        self.assertEqual(codes, [0, 0, 0, 0], out)
        self.assertIn(" left at tick ", out[0])
        for text in (out[1], out[3]):
            mask = int(re.search(r"GONE ([0-9a-f]+)", text).group(1), 16)
            self.assertEqual(bin(mask).count("1"), 1, text)   # the same one console, seen by both who stayed

    def test_fifth_console_refused_while_full(self):
        base = random.randrange(20000, 50000)
        host = self.console(base, "host", 4, 0, 5, 0)
        guests = [self.console(base + 10 * k, "join", "127.0.0.1", 5150 + base, f"G{k}", 5, 0) for k in range(1, 4)]
        time.sleep(1)
        extra = self.console(base + 50, "join", "127.0.0.1", 5150 + base, "G5", 5, 0)
        codes, out = self.finish([host, *guests, extra])
        self.assertEqual(codes[:4], [0, 0, 0, 0], out)
        self.assertEqual(codes[4], 3, out[4])   # refused, not silently a fifth

    def relay(self, relay_dir):
        key_file = relay_dir / "key"
        key_file.write_text(KEY, encoding="ascii")
        hello, first, control = free_udp(), free_udp(), free_tcp()
        env = dict(os.environ, RELAY_CONTROL_KEY_FILE=str(key_file), RELAY_HELLO_PORT=str(hello), RELAY_FIRST_PORT=str(first), RELAY_PORTS="1",
                   RELAY_DIRECTORY_UDP=f"127.0.0.1:{free_udp()}", RELAY_CONTROL_PORT=str(control))
        proc = subprocess.Popen([sys.executable, str(ROOT / "tools/net-relay/relay.py")], env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        self.addCleanup(proc.communicate)
        self.addCleanup(proc.kill)
        self.assertIn("listening", proc.stdout.readline())
        return hello, control

    @staticmethod
    def control(port, path, body):
        request = urllib.request.Request(f"http://127.0.0.1:{port}{path}", json.dumps(body).encode(), headers={"X-Relay-Key": KEY, "Content-Type": "application/json"})
        with urllib.request.urlopen(request, timeout=5) as reply:
            return json.load(reply)["port"]

    def test_four_consoles_four_bots_through_the_relay(self):
        with tempfile.TemporaryDirectory(prefix="net-relay-") as tmp:
            hello, control = self.relay(Path(tmp))
            ident, owner, host_token = "ab" * 8, "cd" * 8, "11" * 16
            port = self.control(control, "/alloc", {"key": owner, "id": ident, "token": host_token})
            base = random.randrange(20000, 50000)
            host = self.console(base, "host", 4, 4, 6, 1, "127.0.0.1", hello, host_token)
            guests = []
            time.sleep(.5)   # the relay refuses a join with no live host
            for k in range(1, 4):
                token = f"{k:02x}" * 16
                self.assertEqual(self.control(control, "/join", {"id": ident, "token": token}), port)
                guests.append(self.console(base + 10 * k, "join", "127.0.0.1", port, f"G{k}", 6, 3 if k == 3 else 0, token))
            codes, out = self.finish([host, *guests])
        self.assertEqual(codes, [0, 0, 0, 0], out)
        self.assertIn("START with 4 humans, 4 bots, capacity 4", out[0])
        for text in out[1:3]:
            self.assertEqual(bin(int(re.search(r"GONE ([0-9a-f]+)", text).group(1), 16)).count("1"), 1, text)


if __name__ == "__main__":
    unittest.main()
