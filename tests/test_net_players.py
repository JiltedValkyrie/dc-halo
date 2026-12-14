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
SH4ZAM = Path(os.environ.get("SH4ZAM", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam"))) / "include"
FLAGS = ["-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror", "-DDCE_MULTIPLAYER=1", "-I", str(ROOT / "src"), "-I", str(SH4ZAM)]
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

    @staticmethod
    def kills(text):
        row = re.findall(r"FINAL \S+ humans (\d) bots (\d)(?: slot \d)? kills ([\d ]+)", text)[-1]
        return int(row[0]), int(row[1]), [int(k) for k in row[2].split()]

    def sim_env_console(self, offset, *args, drop=None, stall_ok=False):
        env = dict(os.environ, NET_PC_PORT_OFFSET=str(offset), NET_DEMO_LOSS="0")
        if stall_ok:
            env["SIM_STALL_OK"] = "1"
        if drop:
            env["SIM_DROP"] = drop
        return subprocess.Popen([str(self.exe), *map(str, args)], env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)

    def test_modem_like_stall_under_the_drop_timer_keeps_the_seat(self):
        base = random.randrange(20000, 50000)
        host = self.sim_env_console(base, "host", 2, 1, 16, 0, stall_ok=True)
        guest = self.sim_env_console(base + 10, "join", "127.0.0.1", 5150 + base, "G1", 16, 0, drop="3,12")
        codes, out = self.finish([host, guest], 60)
        self.assertEqual(codes, [0, 0], out)
        self.assertNotIn(" left at tick ", out[0])
        self.assertNotIn(" back, ", out[0])

    def test_drop_then_rejoin_keeps_slot_and_kills(self):
        base = random.randrange(20000, 50000)
        host = self.console(base, "host", 3, 1, 30, 1)
        stays = self.console(base + 10, "join", "127.0.0.1", 5150 + base, "G1", 30, 0)
        time.sleep(.3)
        back = self.sim_env_console(base + 20, "join", "127.0.0.1", 5150 + base, "G2", 30, 0, drop="3,17")
        codes, out = self.finish([host, stays, back], 75)
        self.assertEqual(codes, [0, 0, 0], out)
        self.assertIn(" left at tick ", out[0])
        kept = re.search(r"slot (\d) back, kills (\d+)", out[0])
        self.assertIsNotNone(kept, out[0])
        self.assertGreater(int(kept.group(2)), 0)   # the numbers from before the drop
        self.assertIn(f"slot {kept.group(1)} of 3 humans", out[2].split("session lost")[1])
        rows = [self.kills(text) for text in out]
        self.assertEqual({r[0] for r in rows}, {3})
        self.assertGreater(rows[0][2][int(kept.group(1))], int(kept.group(2)))

    def test_reset_console_rejoins_by_name_and_colour(self):
        base = random.randrange(20000, 50000)
        host = self.console(base, "host", 2, 1, 26, 1)
        first = self.console(base + 10, "join", "127.0.0.1", 5150 + base, "G1", 26, 0)
        time.sleep(4)
        first.kill(); first.communicate()   # no BYE, memory gone
        time.sleep(16)
        again = self.console(base + 20, "join", "127.0.0.1", 5150 + base, "G1", 5, 0)
        codes, out = self.finish([host, again], 45)
        self.assertEqual(codes, [0, 0], out)
        self.assertRegex(out[0], r"slot 1 back, kills [1-9]")

    def test_late_join_takes_a_bot_and_all_agree(self):
        base = random.randrange(20000, 50000)
        host = self.console(base, "host", 2, 2, 12, 0)
        early = self.console(base + 10, "join", "127.0.0.1", 5150 + base, "G1", 12, 0)
        time.sleep(3)
        late = self.console(base + 20, "join", "127.0.0.1", 5150 + base, "LATE", 8, 0)
        codes, out = self.finish([host, early, late], 45)
        self.assertEqual(codes, [0, 0, 0], out)
        self.assertIn("slot 2 new, kills 0, 3 humans 1 bots", out[0])
        self.assertEqual([self.kills(text)[:2] for text in out], [(3, 1)] * 3)
        self.assertIn("new list, slot 1 of 3 humans + 1 bots", out[1])

    def test_late_join_adds_a_player_with_no_bots(self):
        base = random.randrange(20000, 50000)
        host = self.console(base, "host", 2, 0, 10, 0)
        early = self.console(base + 10, "join", "127.0.0.1", 5150 + base, "G1", 10, 0)
        time.sleep(3)
        late = self.console(base + 20, "join", "127.0.0.1", 5150 + base, "LATE", 6, 0)
        codes, out = self.finish([host, early, late], 45)
        self.assertEqual(codes, [0, 0, 0], out)
        self.assertIn("slot 2 new, kills 0, 3 humans 0 bots", out[0])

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

    def test_rejoin_and_late_join_through_the_relay(self):
        with tempfile.TemporaryDirectory(prefix="net-relay-") as tmp:
            hello, control = self.relay(Path(tmp))
            ident, owner, host_token = "ab" * 8, "cd" * 8, "11" * 16
            port = self.control(control, "/alloc", {"key": owner, "id": ident, "token": host_token})
            base = random.randrange(20000, 50000)
            host = self.console(base, "host", 2, 1, 28, 1, "127.0.0.1", hello, host_token)
            time.sleep(.5)
            first = f"{1:02x}" * 16
            self.assertEqual(self.control(control, "/join", {"id": ident, "token": first}), port)
            back = self.sim_env_console(base + 10, "join", "127.0.0.1", port, "G1", 28, 0, first, drop="2,17")
            time.sleep(6)
            token = f"{2:02x}" * 16
            self.assertEqual(self.control(control, "/join", {"id": ident, "token": token}), port)
            late = self.console(base + 20, "join", "127.0.0.1", port, "LATE", 14, 0, token)
            codes, out = self.finish([host, back, late], 70)
        self.assertEqual(codes, [0, 0, 0], out)
        self.assertRegex(out[0], r"slot 1 back, kills [1-9]")
        self.assertRegex(out[0], r"slot 2 new, kills 0, 3 humans 0 bots")
        self.assertEqual({self.kills(text)[:2] for text in out}, {(3, 0)})


if __name__ == "__main__":
    unittest.main()
