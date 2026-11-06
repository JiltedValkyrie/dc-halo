"""Opt-in Chupathingy/OpenCE discovery spike; never joins or changes a game.

Run from the repository root: python -m tools.net.chupathingy_probe --crossplay
The existing native discovery probe owns framing, nonce checks, sockets and
budgets. This wrapper only evaluates the current DCE native-client boundary.
It is a developer tool, NOT the runtime CROSSPLAY implementation.
"""
from __future__ import annotations

import argparse
import json
from typing import Mapping, Sequence

from tools.net import opence_discovery as native

BASE_REVISION = "3855458d1c9afa33487b23b2b91b3dfea01f379d"
CHUPATHINGY_REVISION = "a693af691945cf3941dd8e7a7c2242e783e8fdbd"
VITA_REFERENCE_REVISION = "cbcdbe8c76430cfb61eb4fbf0e465f01d7503d28"
NATIVE_NETWORK_VERSION = 41
# These are the EXISTING experimental native adapter's limits, NOT DCE v7's.
NATIVE_MAX_PLAYERS = 2
SUPPORTED_MAP_NAMES = frozenset({
    "bloodgulch", "levels\\test\\bloodgulch\\bloodgulch",
})


def _integer(data: Mapping[str, object], key: str) -> int:
    value = data.get(key)
    if type(value) is not int:
        raise ValueError(f"advertisement field {key} must be an integer")
    return value


def assess(advertisement: Mapping[str, object]) -> list[str]:
    """Explain discovery-level blockers; an empty list NEVER grants readiness.

    Input is the metadata returned by native.decode_advertisement, not a raw
    packet. Host identity, map provenance, settings, objects and gameplay still
    need separate validation even when the advertisement fits this profile.
    """
    reasons: list[str] = []
    version = _integer(advertisement, "network_version")
    maximum = _integer(advertisement, "maximum_players")
    players = _integer(advertisement, "players")
    engine = _integer(advertisement, "engine_type")
    kind = _integer(advertisement, "game_kind")
    if not 0 <= players <= maximum <= 128 or maximum == 0:
        raise ValueError("invalid advertised player capacity")
    for field in ("distributed", "in_progress", "open_to_joins"):
        if type(advertisement.get(field)) is not bool:
            raise ValueError(f"advertisement field {field} must be a boolean")
    map_name = advertisement.get("map_name")
    if not isinstance(map_name, str):
        raise ValueError("advertisement map_name must be text")
    if version != NATIVE_NETWORK_VERSION:
        reasons.append(f"native adapter requires network {NATIVE_NETWORK_VERSION}; no version spoofing or fallback")
    if not advertisement["distributed"]:
        reasons.append("host does not advertise distributed netcode")
    if maximum > NATIVE_MAX_PLAYERS:
        reasons.append("current native adapter permits at most two player slots; DCE v7 limits are separate")
    if players >= maximum:
        reasons.append("advertised game is full")
    if advertisement["in_progress"]:
        reasons.append("native join-in-progress is not qualified")
    if not advertisement["open_to_joins"]:
        reasons.append("host is not accepting joins")
    if engine != 2 or kind != 0:
        reasons.append("initial native profile requires stock Slayer; complete rules still need validation")
    if map_name.replace("/", "\\").lower() not in SUPPORTED_MAP_NAMES:
        reasons.append("initial native profile requires the verified Xbox Blood Gulch conversion")
    return reasons


def probe(*, crossplay: bool = False, host: str = "127.0.0.1",
          port: int = native.SERVER_PORT, timeout: float = 3.0) -> dict:
    """OFF makes no query. ON reuses bounded, IPv4-loopback-only discovery.

    No TCP join, precache/loaded acknowledgements, public server queries,
    tunnel setup, Delta account operations, or changes to the DCE session.
    """
    if type(crossplay) is not bool:
        raise ValueError("crossplay must be an explicit boolean")
    if not crossplay:
        return {"event": "disabled", "crossplay": False,
                "query_attempted": False, "join_attempted": False,
                "gameplay_accepted": False}
    if native.NETWORK_VERSION != NATIVE_NETWORK_VERSION:
        raise ValueError("native discovery contract changed; re-audit the spike before querying")
    result = native.query(host=host, port=port, timeout=timeout)
    advertisement = result.get("advertisement")
    if not isinstance(advertisement, dict):
        raise ValueError("native discovery returned no advertisement")
    blockers = assess(advertisement)
    # Copy only the existing probe's sanitized public metadata. No tokens or
    # raw packets are accepted/output by this wrapper.
    return {
        "event": "profile_blocked" if blockers else "discovery_candidate",
        "crossplay": True, "query_attempted": True, "join_attempted": False,
        "gameplay_accepted": False, "peer_identity": "unverified",
        "blockers": blockers, "advertisement": advertisement,
        "searches_sent": result.get("searches_sent"),
        "ignored_datagrams": result.get("ignored_datagrams"),
        "base_revision": BASE_REVISION,
        "native_revision_contract": native.OPENCE_REVISION,
        "chupathingy_reference": CHUPATHINGY_REVISION,
        "vita_reference": VITA_REFERENCE_REVISION,
        "evidence": "discovery_only_not_admission_or_gameplay",
    }


def main(argv: Sequence[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--crossplay", action="store_true",
                        help="explicitly permit the local native discovery probe")
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=native.SERVER_PORT)
    parser.add_argument("--timeout", type=float, default=3.0)
    args = parser.parse_args(argv)
    try:
        result = probe(crossplay=args.crossplay, host=args.host,
                       port=args.port, timeout=args.timeout)
        code = 2 if result["event"] == "profile_blocked" else 0
    except native.CompatibilityError as exc:
        result = {"event": "unsupported", "reason": str(exc),
                  "join_attempted": False, "gameplay_accepted": False}
        code = 2
    except (ValueError, OSError) as exc:
        result = {"event": "failed", "reason": str(exc),
                  "join_attempted": False, "gameplay_accepted": False}
        code = 1
    print(json.dumps(result, sort_keys=True))
    return code


if __name__ == "__main__":
    raise SystemExit(main())
