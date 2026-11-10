"""Explicit local/LAN admission using the existing native C session codec.

This tool can join a controlled host's lobby; it NEVER claims map readiness,
loads a map, emits gameplay inputs, or completes a playable DCE match.
No network activity unless --crossplay is supplied. No public endpoints.
"""
from __future__ import annotations
import argparse
import ctypes as C
import ipaddress
import json
from pathlib import Path
import secrets
import select
import socket
import struct
import sys
import time
from typing import Any
from tools.net import opence_discovery as native

NETWORKS = (32, 42)
MAX_RECEIVE = 256 * 1024
MAX_MESSAGES = 1024
PRIVATE = tuple(ipaddress.ip_network(x) for x in ("10.0.0.0/8", "172.16.0.0/12", "192.168.0.0/16"))


def endpoint(host: str, port: int, lan: bool) -> tuple[str, int]:
    address = ipaddress.ip_address(host)
    if address.version != 4 or not (address.is_loopback or (lan and any(address in n for n in PRIVATE))):
        raise ValueError("Use IPv4 loopback, or --lan with an explicit RFC1918 host; public hosts are refused.")
    if type(port) is not int or not 1 <= port <= 65535:
        raise ValueError("Port must be 1..65535.")
    return str(address), port


def discover(host: str, port: int, timeout: float) -> tuple[dict, bytes]:
    nonce = secrets.token_bytes(8)
    deadline = time.monotonic() + min(timeout, 3.0)
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
        s.bind(("127.0.0.1" if ipaddress.ip_address(host).is_loopback else "0.0.0.0", 0))
        s.connect((host, port))
        request = native.encode_search(s.getsockname()[1], nonce)
        attempts = received = 0
        next_send = 0.0
        while time.monotonic() < deadline and received < native.MAX_DATAGRAMS:
            now = time.monotonic()
            if attempts < 3 and now >= next_send:
                s.send(request)
                attempts += 1
                next_send = now + 0.5
            wake = min(deadline, next_send) if attempts < 3 else deadline
            s.settimeout(max(0.001, wake - time.monotonic()))
            try:
                packet = s.recv(native.ADVERTISEMENT_BYTES + 1)
            except socket.timeout:
                continue
            received += 1
            try:
                if len(packet) != native.ADVERTISEMENT_BYTES:
                    continue
                version = struct.unpack_from("<H", packet, 3 + 90)[0]
                if version not in NETWORKS:
                    # Validate correlation first; unrelated noise must not veto a host.
                    native.decode_advertisement(packet, nonce)
                    raise native.CompatibilityError("Unaudited native network version.")
                a = native.decode_advertisement(packet, nonce, network_version=version)
            except native.CompatibilityError:
                raise
            except native.PacketError:
                continue
            if a["server_port"] != port:
                raise ValueError("Advertisement attempted to change the selected endpoint.")
            if (a["network_version"] not in NETWORKS or a["maximum_players"] > 2 or
                a["players"] >= a["maximum_players"] or a["in_progress"] or
                not a["open_to_joins"] or a["engine_type"] != 2 or a["game_kind"] != 0 or
                a["map_name"].replace("/", "\\").lower() not in
                    ("bloodgulch", "levels\\test\\bloodgulch\\bloodgulch")):
                raise ValueError("Host exceeds the bounded v32-or-v42/Blood Gulch/Slayer/two-slot admission profile.")
            # Only extract after exact layout/nonce/endpoint/version validation.
            # This is an admission token, never an authentication claim/log field.
            return a, packet[3 + 260:3 + 276]
    raise TimeoutError("No supported correlated advertisement before the deadline.")


class Native:
    def __init__(self, library: Path, name: str, token: bytes, version: int = 42) -> None:
        if len(token) != 16:
            raise ValueError("Invalid token length.")
        self.lib = C.CDLL(str(library.resolve()))
        self.lib.chupa_host_new.argtypes = [C.c_char_p, C.c_void_p, C.c_uint, C.c_uint]
        self.lib.chupa_host_new.restype = C.c_void_p
        self.lib.chupa_host_free.argtypes = [C.c_void_p]
        self.lib.chupa_host_free.restype = None
        self.lib.chupa_host_next.argtypes = [C.c_void_p, C.c_void_p, C.c_uint, C.c_uint]
        self.lib.chupa_host_next.restype = C.c_int
        self.lib.chupa_host_exit.argtypes = [C.c_void_p, C.c_void_p, C.c_uint]
        self.lib.chupa_host_exit.restype = C.c_int
        self.lib.chupa_host_sent.argtypes = [C.c_void_p]
        self.lib.chupa_host_sent.restype = C.c_int
        self.lib.chupa_host_feed.argtypes = [C.c_void_p, C.c_void_p, C.c_uint, C.c_uint]
        self.lib.chupa_host_feed.restype = C.c_int
        self.lib.chupa_host_info.argtypes = [C.c_void_p, C.POINTER(C.c_uint), C.c_uint]
        self.lib.chupa_host_info.restype = C.c_int
        self.ptr = self.lib.chupa_host_new(name.encode("ascii"), C.create_string_buffer(token), self.now(), version)
        if not self.ptr:
            raise ValueError("Native session refused the name or initial state.")

    @staticmethod
    def now() -> int:
        return int(time.monotonic() * 1000) & 0xFFFFFFFF

    def close(self) -> None:
        if self.ptr:
            self.lib.chupa_host_free(self.ptr)
            self.ptr = None

    def info(self) -> dict:
        v = (C.c_uint * 8)()
        admitted = self.lib.chupa_host_info(self.ptr, v, len(v))
        return dict(admitted=bool(admitted), phase=v[0], reason=v[1], rejection=v[2],
                    revision=v[3], players=v[4], local_player=bool(v[5]),
                    precached=bool(v[6]), loaded=bool(v[7]))

    def next(self) -> bytes:
        b = C.create_string_buffer(350)
        n = self.lib.chupa_host_next(self.ptr, b, len(b), self.now())
        if n < 0:
            raise ValueError("Native lifecycle rejected the session.")
        return b.raw[:n]

    def leave(self, sock: socket.socket) -> bool:
        """Bounded normal lobby departure; close still runs on failure."""
        b = C.create_string_buffer(8)
        n = self.lib.chupa_host_exit(self.ptr, b, len(b))
        if n <= 0:
            return False
        pending = memoryview(b.raw[:n])
        end = time.monotonic() + 1.0
        while pending and time.monotonic() < end:
            _, writable, _ = select.select([], [sock], [], 0.02)
            if not writable:
                continue
            try:
                count = sock.send(pending)
            except BlockingIOError:
                continue
            except OSError:
                return False
            if count <= 0:
                return False
            pending = pending[count:]
        return not pending and self.lib.chupa_host_sent(self.ptr) == 1

    def sent(self) -> None:
        if self.lib.chupa_host_sent(self.ptr) != 1:
            raise ValueError("Settings changed during a queued write; reconnect required.")

    def feed(self, data: bytes) -> None:
        if self.lib.chupa_host_feed(self.ptr, C.create_string_buffer(data), len(data), self.now()) < 0:
            raise ValueError("Native C codec rejected the host stream.")


def run(*, crossplay: bool = False, host: str = "127.0.0.1", port: int = 5150,
        timeout: float = 10, lan: bool = False, name: str = "DCEPOC",
        library: Path = Path("build/chupathingy-poc/libchupathingy_poc.so")) -> dict[str, Any]:
    result: dict[str, Any] = {"event": "disabled", "query_attempted": False,
        "join_attempted": False, "admission_succeeded": False, "gameplay_accepted": False,
        "precache_sent": False, "loaded_sent": False, "peer_identity": "unverified"}
    if type(crossplay) is not bool:
        raise ValueError("Crossplay must be an explicit boolean.")
    if not crossplay:
        return result
    host, port = endpoint(host, port, lan)
    if not 0 < timeout <= 30 or not 1 <= len(name) <= 11 or not all(32 <= ord(c) <= 126 for c in name):
        raise ValueError("Timeout must be in (0,30]; name must be 1..11 printable ASCII characters.")
    if not library.is_file():
        raise FileNotFoundError("Build the host library with tools/net/build_chupathingy_poc.py first.")
    peer: Native | None = None
    try:
        result["query_attempted"] = True
        advertisement, token = discover(host, port, timeout)
        result["network_version"] = advertisement["network_version"]
        peer = Native(library, name, token, advertisement["network_version"])
        del token
        deadline = time.monotonic() + timeout
        received = messages = 0
        # TCP connection uses exactly the previously selected and queried endpoint.
        with socket.create_connection((host, port), timeout=min(timeout, 3)) as s:
            s.setblocking(False)
            pending = memoryview(b"")
            while time.monotonic() < deadline:
                info = peer.info()
                if info["admitted"]:
                    result.update(event="admitted", admission_succeeded=True,
                        players=info["players"], settings_revision=info["revision"],
                        precache_sent=info["precached"], loaded_sent=info["loaded"],
                        evidence="real_socket_native_C_admission_only")
                    result["leave_sent"] = peer.leave(s)
                    return result
                if not pending:
                    data = peer.next()
                    if data:
                        pending = memoryview(data)
                        messages += 1
                        if data[-1] == 12:
                            result["join_attempted"] = True
                readable, writable, _ = select.select([s], [s] if pending else [], [], 0.02)
                if writable:
                    try:
                        n = s.send(pending)
                    except BlockingIOError:
                        n = None
                    if n == 0:
                        raise ConnectionError("Host closed during a queued request.")
                    if n:
                        pending = pending[n:]
                        if not pending:
                            peer.sent()
                if readable:
                    try:
                        data = s.recv(4096)
                    except BlockingIOError:
                        continue
                    if not data:
                        raise ConnectionError("Host closed the stream.")
                    received += len(data)
                    if received > MAX_RECEIVE or messages > MAX_MESSAGES:
                        raise ValueError("Admission traffic budget exceeded.")
                    peer.feed(data)
            raise TimeoutError("Native admission deadline exceeded.")
    except (OSError, ValueError) as exc:
        result.update(event="failed", reason=str(exc))
        if peer is not None:
            info = peer.info()
            result.update(native_reason=info["reason"], rejection_code=info["rejection"])
        return result
    finally:
        if peer is not None:
            peer.close()


def main() -> int:
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--crossplay", action="store_true")
    p.add_argument("--lan", action="store_true", help="explicitly permit a private LAN host")
    p.add_argument("--host", default="127.0.0.1")
    p.add_argument("--port", type=int, default=5150)
    p.add_argument("--timeout", type=float, default=10)
    p.add_argument("--name", default="DCEPOC")
    suffix = ".dylib" if sys.platform == "darwin" else ".so"
    p.add_argument("--library", type=Path, default=Path("build/chupathingy-poc/libchupathingy_poc" + suffix))
    a = p.parse_args()
    try:
        r = run(**vars(a))
    except (OSError, ValueError) as exc:
        r = {"event": "failed", "reason": str(exc), "query_attempted": False,
             "join_attempted": False, "gameplay_accepted": False}
    print(json.dumps(r, sort_keys=True))
    return 1 if r["event"] == "failed" else 0

if __name__ == "__main__":
    raise SystemExit(main())
