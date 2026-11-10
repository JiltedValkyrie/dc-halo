"""Bounded, loopback-only OpenCE discovery probe; never joins a game.

Wire contract: OpenCE 899219cc, network_messages.c, message_header.c,
data_packet_groups.c, data_encoding.c and network_client_manager.c.
The advertisement is raw little-endian data inside a big-endian header.
This host-only experiment does not alter or link into the DC v1 protocol.
"""
from __future__ import annotations

import argparse
import errno
import ipaddress
import json
import secrets
import socket
import struct
import time

OPENCE_REVISION = "899219cc0a14b03bc12f0517a1e9ee4c37158af8"
CODEC_VERSION = 1
DISCOVERY_VERSION = 2
NETWORK_VERSION = 42
LEGACY_NETWORK_VERSION = 41   # stock OpenCE: a broadband console joins it too (src/net/crossplay_limits.c); asked for by name, the default stays 42
SERVER_PORT = 5150
ADVERTISEMENT_BYTES = 280  # header(2) + codec(1) + raw struct(276) + kind(1)
MAX_DATAGRAMS = 256


class PacketError(ValueError):
    """Malformed, unrelated or uncorrelated datagram."""


class CompatibilityError(PacketError):
    """Correlated advertisement from an unsupported protocol."""


def encode_search(reply_port: int, nonce: bytes) -> bytes:
    if not 1 <= reply_port <= 65535 or len(nonce) != 8:
        raise ValueError("search needs a valid reply port and eight nonce bytes")
    # Two shorts use data_encode_memory(..., -2); nonce bytes are not swapped.
    payload = bytes([CODEC_VERSION]) + struct.pack("!HH", reply_port, DISCOVERY_VERSION)
    payload += nonce + b"\x00"  # _message_client_broadcast_game_search
    return struct.pack("!H", ((len(payload) + 2) << 4) | 12) + payload


def _terminated_text(raw: bytes, encoding: str, width: int) -> str:
    end = next((i for i in range(0, len(raw), width)
                if raw[i:i + width] == bytes(width)), None)
    if end is None:
        raise PacketError("unterminated advertisement text")
    try:
        return raw[:end].decode(encoding)
    except UnicodeDecodeError as exc:
        raise PacketError("invalid advertisement text encoding") from exc


def decode_advertisement(packet: bytes, nonce: bytes, *, network_version: int = NETWORK_VERSION) -> dict:
    """Return public discovery metadata, excluding keys, tokens and raw bytes.

    Version checks establish only this pinned discovery format. They do not
    establish map/gameplay compatibility, authenticate the host, or join it.
    """
    if len(nonce) != 8:
        raise ValueError("expected nonce must contain eight bytes")
    if len(packet) != ADVERTISEMENT_BYTES:
        raise PacketError("wrong advertisement length")
    header, = struct.unpack_from("!H", packet)
    if header >> 4 != len(packet) or header & 15 != 12:
        raise PacketError("invalid message size/type/flags")
    if packet[-1] != 2:
        raise PacketError("not a server advertisement")
    raw = packet[3:-1]
    if raw[:8] != nonce:
        raise PacketError("nonce mismatch")
    if packet[2] != CODEC_VERSION:
        raise CompatibilityError("unsupported packet codec version")
    # Exact layout checked against upstream structs by the C reference harness.
    port, discovery, platform = struct.unpack_from("<HHH", raw, 52)
    network, flags, kind = struct.unpack_from("<HBB", raw, 90)
    if discovery != DISCOVERY_VERSION:
        raise CompatibilityError(f"discovery version {discovery}, expected {DISCOVERY_VERSION}")
    if type(network_version) is not int or network_version not in (32, LEGACY_NETWORK_VERSION, NETWORK_VERSION):
        raise CompatibilityError("unaudited discovery layout requested")
    if network != network_version:
        raise CompatibilityError(f"network version {network}, expected {network_version}")
    if platform != 0 or not flags & 1 or flags & ~7:
        raise CompatibilityError("unsupported platform or native netcode flags")
    engine, machines, players, maximum, score, game_flags = struct.unpack_from("<hhhhhH", raw, 248)
    if not port or not 0 <= players <= maximum <= 128 or not 0 <= machines <= 128:
        raise PacketError("invalid port or player/machine counts")
    return {
        "server_port": port,
        "codec_version": packet[2],
        "discovery_version": discovery,
        "network_version": network,
        "distributed": bool(flags & 1),
        "in_progress": bool(flags & 2),
        "dedicated": bool(flags & 4),
        "game_kind": kind,
        "game_name": _terminated_text(raw[58:90], "utf-16-le", 2),
        "map_version": struct.unpack_from("<i", raw, 116)[0],
        "map_name": _terminated_text(raw[120:248], "utf-8", 1),
        "engine_type": engine,
        "machines": machines,
        "players": players,
        "maximum_players": maximum,
        "score_to_win": score,
        "open_to_joins": bool(game_flags & 2),
    }


def query(host: str = "127.0.0.1", port: int = SERVER_PORT, timeout: float = 3) -> dict:
    """Send at most three searches to one local endpoint, with a hard deadline.

    An ephemeral source port requests OpenCE's direct reply, avoiding broadcast
    delivery/client-port conflicts. Connected UDP filters other source endpoints.
    """
    address = ipaddress.ip_address(host)
    if address.version != 4 or not address.is_loopback:
        raise ValueError("this spike only queries an IPv4 loopback host")
    if not 1 <= port <= 65535 or not 0 < timeout <= 30:
        raise ValueError("port must be 1..65535 and timeout must be in (0, 30]")
    nonce = secrets.token_bytes(8)
    start = time.monotonic()
    deadline, next_send = start + timeout, start
    sent = received = ignored = 0
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind(("127.0.0.1", 0))
        sock.connect((str(address), port))
        search = encode_search(sock.getsockname()[1], nonce)
        while time.monotonic() < deadline and received < MAX_DATAGRAMS:
            now = time.monotonic()
            if sent < 3 and now >= next_send:
                sock.send(search)
                sent += 1
                next_send = now + 0.5
            wake = min(deadline, next_send) if sent < 3 else deadline
            sock.settimeout(max(0.001, wake - time.monotonic()))
            try:
                packet = sock.recv(ADVERTISEMENT_BYTES + 1)
            except socket.timeout:
                continue
            except OSError as exc:
                if getattr(exc, "winerror", None) == 10040:  # WSAEMSGSIZE
                    received += 1
                    ignored += 1
                    continue
                if exc.errno == errno.ECONNREFUSED or getattr(exc, "winerror", None) == 10054:
                    raise ConnectionError("no UDP listener at the local endpoint") from exc
                raise
            received += 1
            try:
                metadata = decode_advertisement(packet, nonce)
            except CompatibilityError:
                raise
            except PacketError:
                ignored += 1
                continue
            return {
                "event": "advertisement_received",
                "evidence": "discovery_only_peer_identity_unverified",
                "join_attempted": False,
                "opence_revision_contract": OPENCE_REVISION,
                "endpoint": f"{address}:{port}",
                "searches_sent": sent,
                "ignored_datagrams": ignored,
                "elapsed_ms": round((time.monotonic() - start) * 1000, 1),
                "advertisement": metadata,
            }
    if received >= MAX_DATAGRAMS:
        raise PacketError("receive budget exhausted without a supported advertisement")
    raise TimeoutError("no supported advertisement before deadline")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=SERVER_PORT)
    parser.add_argument("--timeout", type=float, default=3)
    args = parser.parse_args()
    try:
        result = query(args.host, args.port, args.timeout)
    except CompatibilityError as exc:
        result = {"event": "unsupported", "reason": str(exc), "join_attempted": False}
        code = 2
    except (ValueError, OSError) as exc:
        result = {"event": "failed", "reason": str(exc), "join_attempted": False}
        code = 1
    else:
        code = 0
    print(json.dumps(result, sort_keys=True))
    return code


if __name__ == "__main__":
    raise SystemExit(main())
