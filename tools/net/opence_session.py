"""Loopback-only native OpenCE v41 reliable-session experiment.

Pinned contract: source/networking/network_messages.c, network_connection.c,
network_client_manager.c and network_client_message_handler.c at 899219cc.
Default: machine admission and settings. --synthetic-start additionally asks
for one synthetic player and acknowledges map readiness to inspect BEGIN_GAME.
That option does not load a map, send CLIENT_LOADED, or prove playable crossplay.
No DCE runtime code imports this module; Dreamcast memory cost is zero.
"""
from __future__ import annotations

import argparse
import hashlib
import ipaddress
import json
import secrets
import socket
import struct
import time

from tools.net.opence_discovery import (
    ADVERTISEMENT_BYTES, CODEC_VERSION, OPENCE_REVISION, PacketError,
    CompatibilityError, decode_advertisement, encode_search, _terminated_text,
)

SETTINGS_SIZE = 13136
FRAGMENT_SIZE = 3584
MAX_MESSAGES = 256
MAX_BYTES = 1024 * 1024
MACHINE_OFFSET = 0x114
PLAYER_COUNT_OFFSET = MACHINE_OFFSET + 128 * 0x44
PLAYER_OFFSET = PLAYER_COUNT_OFFSET + 2


def frame(kind: int, payload: bytes) -> bytes:
    """Codec v1, packet kind suffix; no struct padding appears on the wire."""
    size = len(payload) + 4
    if not 0 <= kind < 35 or not 4 <= size <= 0xFFF:
        raise ValueError("invalid message kind or size")
    return struct.pack("!HB", (size << 4) | 12, CODEC_VERSION) + payload + bytes([kind])


def wide_name(name: str, units: int) -> bytes:
    if not name or any(ord(c) < 32 or ord(c) > 126 for c in name):
        raise ValueError("probe name must be printable ASCII")
    raw = name.encode("utf-16-be")
    if len(raw) >= units * 2:
        raise ValueError("probe name is too long")
    return raw.ljust(units * 2, b"\0")


def encode_join(name: str, token: bytes) -> bytes:
    if len(token) != 16:
        raise ValueError("join token must contain sixteen bytes")
    # Synthetic hardware identity, not the owner's device ID. No linked account.
    return frame(12, wide_name(name, 32) + token + b"0" * 32 + bytes(234))


def encode_settings_request(name: str, machine: int) -> bytes:
    if not 0 <= machine < 128:
        raise ValueError("invalid machine index")
    return frame(15, wide_name(name, 32) + bytes([machine]))


def encode_player(name: str, machine: int) -> bytes:
    if not 0 <= machine < 128:
        raise ValueError("invalid machine index")
    # network_client_manager.c:add_player: color 0, icon/team/list NONE.
    return frame(13, wide_name(name, 12) + struct.pack("!hhbbbb", 0, -1, machine, 0, -1, -1))


class StreamDecoder:
    """Incremental framing, bounded even when TCP splits or combines messages."""

    def __init__(self):
        self.pending = bytearray()

    def feed(self, data: bytes) -> list[tuple[int, bytes]]:
        self.pending.extend(data)
        if len(self.pending) > 65536:
            raise PacketError("stream buffer budget exceeded")
        result = []
        while len(self.pending) >= 2:
            header, = struct.unpack_from("!H", self.pending)
            size = header >> 4
            message_type = (header >> 2) & 3
            if header & 3 or message_type not in (2, 3) or not 4 <= size <= 0xFFF:
                raise PacketError("invalid stream header")
            if len(self.pending) < size:
                break
            packet = bytes(self.pending[:size])
            del self.pending[:size]
            if message_type == 2:
                # Native extensions use an 8-byte distributed header, not the
                # packet codec. Count them, never interpret as session packets.
                # network_client_message_handler.c:_message_type_data.
                if size < 8:
                    raise PacketError("short distributed message")
                result.append((-1, packet[2:]))
                continue
            if packet[2] != CODEC_VERSION:
                raise CompatibilityError("unsupported session codec version")
            if packet[-1] >= 35:
                raise PacketError("unknown session packet kind")
            result.append((packet[-1], packet[3:-1]))
        return result


class SettingsAssembler:
    def __init__(self):
        self.pending = bytearray()
        self.fragments = 0

    def accept(self, payload: bytes) -> bytes | None:
        if len(payload) != 6 + FRAGMENT_SIZE:
            raise PacketError("wrong settings fragment size")
        total, offset, length = struct.unpack_from("!HHH", payload)
        if total != SETTINGS_SIZE or not 0 < length <= FRAGMENT_SIZE or offset + length > total:
            raise PacketError("unsupported settings layout or fragment bounds")
        if offset == 0:
            self.pending.clear()
            self.fragments = 0
        if offset != len(self.pending):
            raise PacketError("settings fragment out of order")
        self.pending.extend(payload[6:6 + length])
        self.fragments += 1
        if len(self.pending) == total:
            raw = bytes(self.pending)
            self.pending.clear()
            return raw
        return None


def decode_settings(raw: bytes, machine: int) -> dict:
    if len(raw) != SETTINGS_SIZE or not 0 <= machine < 128:
        raise PacketError("invalid complete settings record")
    machines, = struct.unpack_from("<h", raw, 0x112)
    players, = struct.unpack_from("<h", raw, PLAYER_COUNT_OFFSET)
    minimum, maximum, teams = raw[0x10D:0x110]
    difficulty, = struct.unpack_from("<h", raw, 0x110)
    if not 0 <= machines <= 128 or not 0 <= players <= maximum <= 128 or minimum > maximum:
        raise PacketError("invalid settings counts")
    machine_indices = [raw[MACHINE_OFFSET + i * 68 + 64] for i in range(128)]
    active_machines = [i for i in machine_indices if i < 128]
    if len(active_machines) != machines or len(set(active_machines)) != machines or machine not in active_machines:
        raise PacketError("settings machine roster does not match admission")
    roster = []
    for i in range(128):
        entry = raw[PLAYER_OFFSET + i * 32:PLAYER_OFFSET + (i + 1) * 32]
        owner, controller, team, slot = struct.unpack_from("<bbbb", entry, 28)
        if owner >= 0:
            if owner not in active_machines or not 0 <= controller < 4 or slot != i:
                raise PacketError("invalid player roster")
            roster.append({"name": _terminated_text(entry[:24], "utf-16-le", 2),
                           "machine": owner, "controller": controller, "team": team, "slot": slot})
    if len(roster) != players:
        raise PacketError("settings player count does not match roster")
    return {"bytes": len(raw), "sha256": hashlib.sha256(raw).hexdigest(),
            "map_name": _terminated_text(raw[0x24:0xA4], "utf-8", 1),
            "map_version": struct.unpack_from("<i", raw, 0x20)[0],
            "variant_name": _terminated_text(raw[0xA4:0xBC], "utf-16-le", 2),
            "engine_type": struct.unpack_from("<i", raw, 0xBC)[0],
            "machines": machines, "players": players, "minimum_players": minimum,
            "maximum_players": maximum, "maximum_teams": teams, "difficulty": difficulty,
            "roster": roster}


def discover_for_join(host: str, port: int, deadline: float) -> tuple[dict, bytes]:
    nonce = secrets.token_bytes(8)
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as udp:
        udp.bind(("127.0.0.1", 0))
        udp.connect((host, port))
        search = encode_search(udp.getsockname()[1], nonce)
        for _ in range(3):
            udp.settimeout(max(0.001, min(0.5, deadline - time.monotonic())))
            udp.send(search)
            try:
                packet = udp.recv(ADVERTISEMENT_BYTES + 1)
            except socket.timeout:
                if time.monotonic() >= deadline:
                    break
                continue
            meta = decode_advertisement(packet, nonce)
            if meta["server_port"] != port or not meta["open_to_joins"] or meta["in_progress"]:
                raise CompatibilityError("probe requires an open lobby at the requested port")
            # raw advertisement offset 260: token. Never returned in public output.
            return meta, packet[263:279]
    raise TimeoutError("no compatible lobby advertisement before join")


def run_session(host: str = "127.0.0.1", port: int = 5150, timeout: float = 10,
                synthetic_start: bool = False, bad_token: bool = False) -> dict:
    address = ipaddress.ip_address(host)
    if address.version != 4 or not address.is_loopback:
        raise ValueError("session experiment is IPv4 loopback only")
    if not 1 <= port <= 65535 or not 0 < timeout <= 30 or (synthetic_start and bad_token):
        raise ValueError("invalid port, timeout or conflicting experiment modes")
    start = time.monotonic()
    deadline = start + timeout
    metadata, token = discover_for_join(str(address), port, deadline)
    if bad_token:
        token = bytes([token[0] ^ 0xFF]) + token[1:]
    result = {"event": "pending", "evidence": "native_host_synthetic_client_protocol_only",
              "opence_revision_contract": OPENCE_REVISION, "advertisement": metadata,
              "join_attempted": False, "machine_accepted": False, "settings_received": False,
              "synthetic_readiness": synthetic_start, "begin_game_received": False,
              "client_loaded_sent": False, "gameplay_proven": False,
              "bytes_sent": 0, "bytes_received": 0, "messages_received": 0,
              "message_counts": {}, "settings_records": [], "countdowns": []}
    machine = None
    player_requested = ready_sent = False
    decoder, assembler = StreamDecoder(), SettingsAssembler()
    with socket.create_connection((str(address), port), timeout=max(0.001, deadline - time.monotonic())) as tcp:
        def send(packet):
            tcp.settimeout(max(0.001, deadline - time.monotonic()))
            tcp.sendall(packet)
            result["bytes_sent"] += len(packet)

        send(encode_join("DCE wire spike", token))
        result["join_attempted"] = True
        while time.monotonic() < deadline:
            tcp.settimeout(max(0.001, deadline - time.monotonic()))
            try:
                chunk = tcp.recv(16384)
            except socket.timeout:
                break
            if not chunk:
                result["peer_closed"] = True
                break
            result["bytes_received"] += len(chunk)
            if result["bytes_received"] > MAX_BYTES:
                raise PacketError("receive byte budget exhausted")
            finished = False
            for kind, payload in decoder.feed(chunk):
                result["messages_received"] += 1
                if result["messages_received"] > MAX_MESSAGES:
                    raise PacketError("receive message budget exhausted")
                key = "distributed_unprocessed" if kind == -1 else str(kind)
                result["message_counts"][key] = result["message_counts"].get(key, 0) + 1
                if kind == 5:
                    if len(payload) != 2 or machine is not None:
                        raise PacketError("invalid admission rejection")
                    result.update(event="machine_rejected", rejection_reason=struct.unpack("!h", payload)[0])
                    finished = True
                    break
                if kind == 4:
                    if len(payload) != 6 or machine is not None or bad_token:
                        raise PacketError("invalid or unexpected admission acceptance")
                    _, machine = struct.unpack("!Ih", payload)
                    if not 0 <= machine < 128:
                        raise PacketError("invalid admitted machine index")
                    result.update(machine_accepted=True, machine_index=machine)
                    send(encode_settings_request("DCE wire spike", machine))
                elif kind == 6:
                    if machine is None:
                        raise PacketError("settings before machine admission")
                    raw = assembler.accept(payload)
                    if raw is not None:
                        settings = decode_settings(raw, machine)
                        result["settings_records"].append(settings)
                        result["settings_received"] = True
                        # A new dedicated host first advertises an empty variant
                        # before its rotation configures the lobby. Wait for rules.
                        if settings["engine_type"] == 0:
                            continue
                        if not synthetic_start:
                            result["event"] = "admitted_with_settings"
                            finished = True
                            break
                        if not player_requested:
                            send(encode_player("DCE Spike", machine))
                            player_requested = True
                        own_players = [p for p in settings["roster"] if p["machine"] == machine]
                        if own_players and not ready_sent:
                            # Deliberately synthetic readiness. No engine/map is loaded.
                            map_name = settings["map_name"].encode("utf-8")
                            if len(map_name) >= 256:
                                raise PacketError("invalid precache map name")
                            send(frame(19, map_name.ljust(256, b"\0")))
                            send(frame(17, struct.pack("!h", 1)))
                            ready_sent = True
                            result["player_registered"] = True
                elif kind == 7:
                    if len(payload) != 2 or machine is None:
                        raise PacketError("invalid pregame countdown")
                    result["countdowns"].append(struct.unpack("!h", payload)[0])
                elif kind == 8:
                    if len(payload) != 2 or not ready_sent:
                        raise PacketError("unexpected begin-game signal")
                    result.update(event="begin_game_received", begin_game_received=True)
                    finished = True
                    break
            if finished:
                break
        if result["event"] == "pending":
            result["event"] = "incomplete"
        # Graceful pregame exit only while still in the pregame protocol.
        if machine is not None and not result["begin_game_received"]:
            try:
                send(frame(18, bytes(4)))
                result["graceful_pregame_exit_sent"] = True
            except OSError:
                result["graceful_pregame_exit_sent"] = False
    result["elapsed_ms"] = round((time.monotonic() - start) * 1000, 1)
    return result


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=5150)
    parser.add_argument("--timeout", type=float, default=10)
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument("--synthetic-start", action="store_true")
    modes.add_argument("--bad-token", action="store_true")
    args = parser.parse_args()
    try:
        result = run_session(args.host, args.port, args.timeout, args.synthetic_start, args.bad_token)
        code = 0 if result["event"] in ("admitted_with_settings", "begin_game_received") else 1
        if args.bad_token and result["event"] == "machine_rejected" and result["rejection_reason"] == 2:
            code = 0
    except (ValueError, OSError) as exc:
        result, code = {"event": "failed", "reason": str(exc), "gameplay_proven": False}, 1
    print(json.dumps(result, sort_keys=True))
    return code


if __name__ == "__main__":
    raise SystemExit(main())
