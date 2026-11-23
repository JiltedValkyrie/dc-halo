"""Local UDP transport spike using the real DC session C implementation.

Run `python tools/net/pvp_probe.py --help`. No game data or emulator needed.
The separate host and guest processes bind loopback only. Their payload is a
test marker, not a player input or a game snapshot. Success is transport only.
"""
from __future__ import annotations

import argparse
import ctypes as ct
import ipaddress
import json
import os
from pathlib import Path
import select
import socket
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[2]
BUILD = 0x50565031
MAP_CRC = 0xA5A51234  # Synthetic fixture identity, not an asset checksum.
MARKER = b"DCE transport probe v1"
HOST, GUEST = 1, 2
JOINED, REFUSED, CLOSED = 3, 4, 7
INPUT, SNAP, RX_DATA = 7, 8, 2
BUILD_REASON, MAP_REASON, QUIT_REASON = 3, 6, 8
U8 = ct.POINTER(ct.c_ubyte)


def emit(**values):
    print(json.dumps(values, sort_keys=True), flush=True)


def build_bridge(cc: str, output: Path) -> Path:
    """One serial compiler invocation; caller owns the output directory."""
    output.mkdir(parents=True, exist_ok=True)
    library = output / ("pvp_session.dll" if os.name == "nt" else "pvp_session.so")
    cmd = [cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-shared"]
    if os.name != "nt":
        cmd += ["-fPIC"]
    cmd += ["-I", str(ROOT / "src"), str(ROOT / "tools/net/pvp_session_bridge.c"),
            "-o", str(library)]
    subprocess.run(cmd, check=True, timeout=180)
    return library


class Session:
    def __init__(self, library: Path, role: int, build: int, peer_port: int):
        self.lib = ct.CDLL(str(library.resolve()))
        types = {
            "init": (None, [ct.c_int, ct.c_uint32, ct.c_uint32, ct.c_uint16]),
            "tick": (ct.c_uint, [ct.c_uint32, U8]),
            "recv": (ct.c_int, [U8, ct.c_uint, ct.c_uint32, ct.c_uint16,
                                ct.c_uint32, ct.POINTER(ct.c_int), U8,
                                ct.POINTER(ct.c_uint), U8, ct.POINTER(ct.c_uint)]),
            "data": (ct.c_uint, [ct.c_int, U8, ct.c_uint, U8]),
            "bye": (ct.c_uint, [ct.c_int, U8]),
        }
        for name in ("state", "reason", "peer_ip", "peer_port", "map_crc",
                     "session_bytes", "packet_cap", "payload_cap"):
            types[name] = (ct.c_uint32, [])
        for name, (result, args) in types.items():
            fn = getattr(self.lib, "pvp_" + name)
            fn.restype, fn.argtypes = result, args
        self.cap = self.lib.pvp_packet_cap()
        self.out = (ct.c_ubyte * self.cap)()
        self.lib.pvp_init(role, build, int(ipaddress.IPv4Address("127.0.0.1")), peer_port)

    def get(self, name):
        return getattr(self.lib, "pvp_" + name)()

    def peer(self):
        return str(ipaddress.IPv4Address(self.get("peer_ip"))), self.get("peer_port")

    def tick(self, now):
        return bytes(self.out[:self.lib.pvp_tick(now, self.out)])

    def data(self, kind, value):
        buf = (ct.c_ubyte * len(value)).from_buffer_copy(value)
        return bytes(self.out[:self.lib.pvp_data(kind, buf, len(value), self.out)])

    def bye(self, reason):
        return bytes(self.out[:self.lib.pvp_bye(reason, self.out)])

    def receive(self, value, sender, now):
        buf = (ct.c_ubyte * len(value)).from_buffer_copy(value)
        data, reply = (ct.c_ubyte * self.cap)(), (ct.c_ubyte * self.cap)()
        kind, size, reply_size = ct.c_int(), ct.c_uint(), ct.c_uint()
        result = self.lib.pvp_recv(buf, len(value), int(ipaddress.IPv4Address(sender[0])),
                                   sender[1], now, ct.byref(kind), data, ct.byref(size),
                                   reply, ct.byref(reply_size))
        return result, kind.value, bytes(data[:size.value]), bytes(reply[:reply_size.value])


def endpoint(args):
    role = HOST if args.command == "host" else GUEST
    session = Session(args.library, role, args.build, args.peer_port)
    started = time.monotonic()
    completed = data_count = 0
    saw_data = False
    sent_at = -1.0
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind(("127.0.0.1", args.port))
        sock.setblocking(False)
        emit(event="ready", role=args.command, port=sock.getsockname()[1],
             session_bytes=session.get("session_bytes"), packet_cap=session.cap)

        def send(data, address=None):
            if data:
                sock.sendto(data, address or session.peer())

        def leave(reason):
            packet = session.bye(reason)
            for _ in range(3):
                send(packet)

        while time.monotonic() - started < args.timeout:
            now = int((time.monotonic() - started) * 1000)
            send(session.tick(now))
            readable, _, _ = select.select([sock], [], [], 0.01)
            if readable:
                # +1 preserves the protocol's oversized-datagram rejection.
                try:
                    packet, sender = sock.recvfrom(session.cap + 1)
                except OSError as exc:
                    # Winsock discards an oversized datagram with WSAEMSGSIZE;
                    # POSIX instead returns the truncated cap+1 bytes. Both
                    # must drop this packet and keep the listening peer alive.
                    if getattr(exc, "winerror", None) == 10040:
                        continue
                    raise
                result, kind, data, reply = session.receive(packet, sender, now)
                send(reply, sender)
                if result == RX_DATA:
                    expected = INPUT if role == HOST else SNAP
                    if kind != expected or data != MARKER:
                        emit(event="failed", reason="unexpected_probe_payload")
                        return 1
                    data_count += 1
                    saw_data = True
                    if role == HOST:
                        send(session.data(SNAP, data))
                    else:
                        leave(QUIT_REASON)
                        emit(event="passed", evidence="host_udp_transport_only", payloads=data_count)
                        return 0
            state = session.get("state")
            if role == GUEST and state == REFUSED:
                emit(event="refused", reason=session.get("reason"))
                return 3
            if role == GUEST and state == JOINED:
                if session.get("map_crc") != args.map_crc:
                    leave(MAP_REASON)
                    emit(event="refused", reason=MAP_REASON)
                    return 3
                # Repeat the probe input at 10 Hz; this is not a game tick rate.
                if time.monotonic() - sent_at >= 0.1:
                    send(session.data(INPUT, MARKER))
                    sent_at = time.monotonic()
            if role == HOST and state == CLOSED:
                if saw_data and session.get("reason") == QUIT_REASON:
                    completed += 1
                    saw_data = False
                    emit(event="session_completed", count=completed)
                    if completed == args.sessions:
                        emit(event="passed", evidence="host_udp_transport_only", sessions=completed)
                        return 0
            if role == GUEST and state == CLOSED:
                emit(event="failed", reason="host_closed_before_data")
                return 1
        emit(event="failed", reason="probe_deadline", state=session.get("state"), sessions=completed)
        return 1


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    build = commands.add_parser("build", help="compile the host-only C bridge")
    build.add_argument("--cc", default=os.environ.get("CC", "gcc"))
    build.add_argument("--output", type=Path, required=True)
    for name in ("host", "guest"):
        p = commands.add_parser(name, help="run one loopback-only endpoint")
        p.add_argument("--library", type=Path, required=True)
        p.add_argument("--port", type=int, default=0)
        p.add_argument("--peer-port", type=int, required=name == "guest", default=0)
        p.add_argument("--build", type=lambda x: int(x, 0), default=BUILD)
        p.add_argument("--map-crc", type=lambda x: int(x, 0), default=MAP_CRC)
        p.add_argument("--sessions", type=int, default=1)
        p.add_argument("--timeout", type=float, default=10)
    args = parser.parse_args(argv)
    if args.command == "build":
        emit(event="built", library=str(build_bridge(args.cc, args.output)))
        return 0
    if not (0 <= args.port <= 65535 and 0 <= args.peer_port <= 65535
            and 0 <= args.build <= 0xFFFFFFFF and 0 <= args.map_crc <= 0xFFFFFFFF
            and 1 <= args.sessions <= 100 and 0 < args.timeout <= 120):
        parser.error("invalid port, build, map CRC, session count or timeout")
    if args.command == "guest" and not args.peer_port:
        parser.error("guest requires a nonzero peer port")
    return endpoint(args)


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, subprocess.SubprocessError) as exc:
        emit(event="failed", reason=str(exc))
        raise SystemExit(1)
