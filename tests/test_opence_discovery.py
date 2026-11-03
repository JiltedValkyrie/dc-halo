"""Discovery codec/oracle and synthetic UDP fault tests, not crossplay proof."""
import json
import os
from pathlib import Path
import socket
import struct
import subprocess
import threading
import time
import unittest
from unittest import mock

from tools.net import opence_discovery as discovery

FIXTURE_PATH = Path(__file__).parent / "fixtures/opence_discovery_v41.json"
NONCE = bytes.fromhex("0102030405060708")


def fixture():
    return json.loads(FIXTURE_PATH.read_text(encoding="utf-8"))


def advertisement(nonce=NONCE):
    packet = bytearray.fromhex(fixture()["advertisement_hex"])
    packet[3:11] = nonce
    return packet


class DiscoveryCodec(unittest.TestCase):
    def test_search_matches_upstream_fixture(self):
        self.assertEqual(discovery.OPENCE_REVISION, fixture()["opence_revision"])
        self.assertEqual(discovery.encode_search(5151, NONCE).hex(), fixture()["search_hex"])

    def test_advertisement_metadata_matches_upstream_struct_fixture(self):
        result = discovery.decode_advertisement(advertisement(), NONCE)
        self.assertEqual(result, fixture()["advertisement_metadata"])
        for private in ("key", "key_id", "join_game_token", "nonce", "raw"):
            self.assertNotIn(private, result)

    def test_every_truncation_and_trailing_byte_refused(self):
        packet = advertisement()
        for length in range(len(packet)):
            with self.subTest(length=length), self.assertRaises(discovery.PacketError):
                discovery.decode_advertisement(packet[:length], NONCE)
        with self.assertRaises(discovery.PacketError):
            discovery.decode_advertisement(packet + b"\x00", NONCE)

    def test_wrong_header_type_flags_size_and_packet_kind_refused(self):
        original = advertisement()
        for offset, value in ((0, original[0] ^ 1), (1, original[1] ^ 1),
                              (1, original[1] ^ 4), (279, 0)):
            packet = original.copy()
            packet[offset] = value
            with self.subTest(offset=offset, value=value), self.assertRaises(discovery.PacketError):
                discovery.decode_advertisement(packet, NONCE)

    def test_wrong_nonce_refused_before_version_check(self):
        packet = advertisement(bytes(8))
        packet[2] = 255
        with self.assertRaises(discovery.PacketError) as caught:
            discovery.decode_advertisement(packet, NONCE)
        self.assertNotIsInstance(caught.exception, discovery.CompatibilityError)

    def test_all_three_versions_and_netcode_flags_are_checked(self):
        for offset, values in ((2, (0, 2, 41)), (3 + 54, (0, 1, 41)),
                               (3 + 90, (0, 40, 42)), (3 + 92, (0, 4, 9)),
                               (3 + 56, (1,))):
            for value in values:
                packet = advertisement()
                packet[offset] = value
                with self.subTest(offset=offset, value=value), self.assertRaises(discovery.CompatibilityError):
                    discovery.decode_advertisement(packet, NONCE)

    def test_unterminated_and_invalid_utf16_rejected(self):
        for name in (b"a\x00" * 16, b"\x00\xd8" + bytes(30)):
            packet = advertisement()
            packet[3 + 58:3 + 90] = name
            with self.assertRaises(discovery.PacketError):
                discovery.decode_advertisement(packet, NONCE)
        packet = advertisement()
        packet[3 + 120:3 + 248] = b"a" * 128
        with self.assertRaises(discovery.PacketError):
            discovery.decode_advertisement(packet, NONCE)

    def test_bad_counts_and_port_rejected(self):
        for offset, value in ((52, 0), (250, -1), (252, 9), (254, 129)):
            packet = advertisement()
            struct.pack_into("<h", packet, 3 + offset, value)
            with self.subTest(offset=offset), self.assertRaises(discovery.PacketError):
                discovery.decode_advertisement(packet, NONCE)

    def test_nonce_and_port_arguments_checked(self):
        for port, nonce in ((0, NONCE), (65536, NONCE), (1, b"short")):
            with self.assertRaises(ValueError):
                discovery.encode_search(port, nonce)
        with self.assertRaises(ValueError):
            discovery.decode_advertisement(advertisement(), b"")

    def test_local_only_and_finite_deadline_checked_before_socket(self):
        for host, port, timeout in (("192.0.2.1", 5150, 1), ("::1", 5150, 1),
                                    ("127.0.0.1", 0, 1), ("127.0.0.1", 5150, 31),
                                    ("127.0.0.1", 5150, float("nan"))):
            with self.subTest(host=host, port=port, timeout=timeout):
                with mock.patch.object(discovery.socket, "socket") as sock:
                    with self.assertRaises(ValueError):
                        discovery.query(host, port, timeout)
                    sock.assert_not_called()

    def test_receive_budget_bounds_malformed_packet_flood(self):
        with mock.patch.object(discovery.socket, "socket") as factory:
            sock = factory.return_value.__enter__.return_value
            sock.getsockname.return_value = ("127.0.0.1", 60000)
            sock.recv.return_value = b"unrelated"
            with self.assertRaisesRegex(discovery.PacketError, "receive budget"):
                discovery.query()
            self.assertEqual(sock.recv.call_count, discovery.MAX_DATAGRAMS)


class DiscoveryUdp(unittest.TestCase):
    """A synthetic responder checks I/O behavior; it is NOT an OpenCE peer."""
    def setUp(self):
        self.server = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.server.bind(("127.0.0.1", 0))
        self.server.settimeout(2)
        self.errors = []
        self.worker = None

    def tearDown(self):
        if self.worker:
            self.worker.join(3)
        self.server.close()
        if self.worker:
            self.assertFalse(self.worker.is_alive(), "responder must terminate")
        if self.errors:
            raise self.errors[0]

    def respond(self, callback):
        def run():
            try:
                callback()
            except BaseException as exc:
                self.errors.append(exc)
        self.worker = threading.Thread(target=run, daemon=True)
        self.worker.start()

    def query(self, timeout=1.5):
        return discovery.query(port=self.server.getsockname()[1], timeout=timeout)

    def receive_search(self):
        request, endpoint = self.server.recvfrom(256)
        self.assertEqual(len(request), 16)
        nonce = request[7:15]
        self.assertEqual(request, discovery.encode_search(endpoint[1], nonce))
        return nonce, endpoint

    def test_invalid_and_oversized_packets_do_not_poison_valid_reply(self):
        def server():
            nonce, endpoint = self.receive_search()
            for packet in (b"", b"foreign", bytes(512), advertisement(bytes(8)), advertisement(nonce)):
                self.server.sendto(packet, endpoint)
        self.respond(server)
        result = self.query()
        self.assertEqual(result["ignored_datagrams"], 4)
        self.assertFalse(result["join_attempted"])
        self.assertEqual(result["evidence"], "discovery_only_peer_identity_unverified")

    def test_unsupported_correlated_reply_returns_refusal(self):
        def server():
            nonce, endpoint = self.receive_search()
            packet = advertisement(nonce)
            packet[93] = 42
            self.server.sendto(packet, endpoint)
        self.respond(server)
        with self.assertRaises(discovery.CompatibilityError):
            self.query()

    def test_wrong_source_cannot_satisfy_query(self):
        def server():
            nonce, endpoint = self.receive_search()
            with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as other:
                other.sendto(advertisement(nonce), endpoint)
        self.respond(server)
        with self.assertRaises(TimeoutError):
            self.query(0.12)

    def test_search_retries_after_loss(self):
        def server():
            first_nonce, endpoint = self.receive_search()
            second_nonce, second_endpoint = self.receive_search()
            self.assertEqual((first_nonce, endpoint), (second_nonce, second_endpoint))
            self.server.sendto(advertisement(second_nonce), endpoint)
        self.respond(server)
        self.assertEqual(self.query()["searches_sent"], 2)

    def test_silent_server_bounded_deadline_and_retry_count(self):
        start = time.monotonic()
        with self.assertRaises(TimeoutError):
            self.query(1.2)
        self.assertLess(time.monotonic() - start, 3)
        self.server.setblocking(False)
        count = 0
        while True:
            try:
                self.server.recvfrom(256)
                count += 1
            except BlockingIOError:
                break
        self.assertEqual(count, 3)


@unittest.skipUnless(os.environ.get("OPENCE_REFERENCE_EXE"), "compiled upstream oracle not configured")
class UpstreamReference(unittest.TestCase):
    def run_reference(self, *args):
        return subprocess.run([os.environ["OPENCE_REFERENCE_EXE"], *args],
                              check=True, capture_output=True, text=True, timeout=5).stdout.strip()

    def test_source_manifest_matches_recorded_fixture(self):
        path = Path(os.environ["OPENCE_REFERENCE_EXE"]).parent / "source-manifest.json"
        manifest = json.loads(path.read_text(encoding="utf-8"))
        self.assertEqual(manifest["revision"], discovery.OPENCE_REVISION)
        self.assertEqual(manifest["sha256"], fixture()["upstream_sha256"])

    def test_python_search_bytes_and_upstream_decode_agree(self):
        for port, nonce in ((1, bytes(8)), (5151, NONCE), (65535, bytes(range(248, 256)))):
            with self.subTest(port=port):
                packet = discovery.encode_search(port, nonce)
                self.assertEqual(packet.hex(), self.run_reference("search", str(port), nonce.hex()))
                self.assertEqual(self.run_reference("decode-search", packet.hex()),
                                 f"{port} 2 1 {nonce.hex()}")

    def test_python_decodes_upstream_encoded_advertisement(self):
        packet_hex = self.run_reference("advertise", NONCE.hex())
        self.assertEqual(packet_hex, fixture()["advertisement_hex"])
        self.assertEqual(discovery.decode_advertisement(bytes.fromhex(packet_hex), NONCE),
                         fixture()["advertisement_metadata"])


if __name__ == "__main__":
    unittest.main()
