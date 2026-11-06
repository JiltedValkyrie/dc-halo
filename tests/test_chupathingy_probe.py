"""Synthetic metadata/opt-in tests, not evidence of live Chupathingy play."""
from __future__ import annotations

import contextlib
import io
import json
import socket
import struct
import threading
import unittest
from unittest.mock import patch

from tools.net import chupathingy_probe as spike


def advertisement(**changes):
    result = dict(network_version=41, maximum_players=2, players=1,
                  engine_type=2, game_kind=0, distributed=True,
                  in_progress=False, open_to_joins=True,
                  map_name="levels\\test\\bloodgulch\\bloodgulch")
    result.update(changes)
    return result


class ChupathingyProbeTests(unittest.TestCase):
    def test_off_never_queries_even_with_bad_endpoint(self):
        with patch.object(spike.native, "query") as query:
            result = spike.probe(host="not-an-address", port=-1)
        query.assert_not_called()
        self.assertEqual(result["event"], "disabled")
        self.assertFalse(result["query_attempted"])

    def test_explicit_boolean_required(self):
        for value in (1, "false", None):
            with self.subTest(value=value), self.assertRaises(ValueError):
                spike.probe(crossplay=value)

    def test_on_reuses_existing_discovery(self):
        with patch.object(spike.native, "query", return_value={
                "advertisement": advertisement(), "searches_sent": 1,
                "ignored_datagrams": 0}) as query:
            result = spike.probe(crossplay=True, host="127.0.0.3", port=5150, timeout=2)
        query.assert_called_once_with(host="127.0.0.3", port=5150, timeout=2)
        self.assertEqual(result["event"], "discovery_candidate")
        self.assertFalse(result["join_attempted"])
        self.assertFalse(result["gameplay_accepted"])
        self.assertEqual(result["peer_identity"], "unverified")

    def test_contract_drift_fails_before_network(self):
        with patch.object(spike.native, "NETWORK_VERSION", 42), \
             patch.object(spike.native, "query") as query:
            with self.assertRaises(ValueError):
                spike.probe(crossplay=True)
        query.assert_not_called()

    def test_non_loopback_is_rejected_by_existing_query(self):
        with self.assertRaises(ValueError):
            spike.probe(crossplay=True, host="192.0.2.1")

    def test_other_versions_are_not_remapped(self):
        for version in (7, 18, 29, 32, 38, 39, 40, 42):
            with self.subTest(version=version):
                reasons = spike.assess(advertisement(network_version=version))
                self.assertTrue(any("no version spoofing" in x for x in reasons))

    def test_native_capacity_not_dce_capacity(self):
        for maximum in (3, 4, 8, 128):
            with self.subTest(maximum=maximum):
                self.assertTrue(any("two player slots" in x for x in
                                    spike.assess(advertisement(maximum_players=maximum))))

    def test_map_names_are_not_arbitrary_suffixes(self):
        for name in ("bloodgulch", "LEVELS/TEST/BLOODGULCH/BLOODGULCH"):
            self.assertEqual(spike.assess(advertisement(map_name=name)), [])
        for name in ("custom_maps\\bloodgulch", "../bloodgulch", "midship", "sidewinder"):
            self.assertTrue(any("Blood Gulch" in x for x in
                                spike.assess(advertisement(map_name=name))))

    def test_stock_slayer_only(self):
        for changes in ({"engine_type": 1}, {"game_kind": 1}, {"engine_type": 0}):
            self.assertTrue(any("stock Slayer" in x for x in
                                spike.assess(advertisement(**changes))))

    def test_full_closed_in_progress_and_nondistributed(self):
        for changes, message in (({"players": 2}, "full"),
                                 ({"open_to_joins": False}, "not accepting"),
                                 ({"in_progress": True}, "join-in-progress"),
                                 ({"distributed": False}, "distributed")):
            with self.subTest(changes=changes):
                self.assertTrue(any(message in x for x in
                                    spike.assess(advertisement(**changes))))

    def test_empty_dedicated_lobby_not_a_gameplay_pass(self):
        self.assertEqual(spike.assess(advertisement(players=0)), [])

    def test_malformed_metadata(self):
        for changes in ({"players": -1}, {"players": 3}, {"maximum_players": 0},
                        {"maximum_players": 129}, {"network_version": True},
                        {"distributed": 1}, {"map_name": None}):
            with self.subTest(changes=changes), self.assertRaises(ValueError):
                spike.assess(advertisement(**changes))

    def test_missing_metadata(self):
        with patch.object(spike.native, "query", return_value={}):
            with self.assertRaises(ValueError):
                spike.probe(crossplay=True)

    def test_metadata_is_not_mutated(self):
        value = advertisement()
        before = dict(value)
        spike.assess(value)
        self.assertEqual(value, before)

    def cli(self, args):
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            code = spike.main(args)
        return code, json.loads(output.getvalue())

    def test_cli_defaults_off(self):
        with patch.object(spike.native, "query") as query:
            code, value = self.cli([])
        query.assert_not_called()
        self.assertEqual((code, value["event"]), (0, "disabled"))

    def test_cli_blocked_has_no_join(self):
        with patch.object(spike.native, "query", return_value={
                "advertisement": advertisement(maximum_players=128)}):
            code, value = self.cli(["--crossplay"])
        self.assertEqual((code, value["event"]), (2, "profile_blocked"))
        self.assertFalse(value["join_attempted"])

    def test_cli_protocol_failure_is_not_retried(self):
        with patch.object(spike.native, "query", side_effect=spike.native.CompatibilityError(
                "network version 32, expected 41")) as query:
            code, value = self.cli(["--crossplay"])
        self.assertEqual(query.call_count, 1)
        self.assertEqual((code, value["event"]), (2, "unsupported"))

    def local_advertisement(self, version=41, wrong_nonce_first=False):
        # A synthetic local UDP peer, not a Chupathingy binary or game session.
        errors = []
        peer = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        peer.bind(("127.0.0.1", 0))
        peer.settimeout(2)
        port = peer.getsockname()[1]

        def serve():
            try:
                search, address = peer.recvfrom(17)
                if len(search) != 16:
                    raise AssertionError("wrong native search size")
                raw = bytearray(276)
                raw[:8] = search[7:15]
                struct.pack_into("<HHH", raw, 52, port, 2, 0)
                struct.pack_into("<HBB", raw, 90, version, 5, 0)
                raw[120:130] = b"bloodgulch"
                struct.pack_into("<hhhhhH", raw, 248, 2, 1, 1, 2, 15, 2)
                raw[260:276] = b"PRIVATE-TOKEN-12"
                packet = struct.pack("!H", 280 << 4 | 12) + b"\x01" + raw + b"\x02"
                if wrong_nonce_first:
                    wrong = bytearray(packet)
                    wrong[3] ^= 1
                    peer.sendto(wrong, address)
                peer.sendto(packet, address)
            except Exception as exc:
                errors.append(exc)

        worker = threading.Thread(target=serve, daemon=True)
        worker.start()
        try:
            return spike.probe(crossplay=True, port=port, timeout=1)
        finally:
            worker.join(timeout=3)
            peer.close()
            self.assertFalse(worker.is_alive(), "synthetic peer did not finish")
            if errors:
                raise errors[0]

    def test_actual_loopback_nonce_filter_and_token_redaction(self):
        result = self.local_advertisement(wrong_nonce_first=True)
        self.assertEqual(result["event"], "discovery_candidate")
        self.assertEqual(result["ignored_datagrams"], 1)
        self.assertFalse(result["join_attempted"])
        self.assertNotIn("PRIVATE-TOKEN", json.dumps(result))

    def test_actual_loopback_older_wire_is_refused(self):
        with self.assertRaises(spike.native.CompatibilityError):
            self.local_advertisement(version=32)

    def test_cli_timeout_is_not_a_pass(self):
        with patch.object(spike.native, "query", side_effect=TimeoutError("deadline")):
            code, value = self.cli(["--crossplay"])
        self.assertEqual((code, value["event"]), (1, "failed"))
        self.assertFalse(value["gameplay_accepted"])


if __name__ == "__main__":
    unittest.main()
