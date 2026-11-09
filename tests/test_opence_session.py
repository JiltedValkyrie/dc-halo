"""Source-traced v42 reliable codec tests; fixtures are synthetic, not live play."""
import struct
import socket
import threading
import unittest
from unittest.mock import patch

from tools.net import opence_session as s


def settings_record(machine=1, with_player=False):
    raw = bytearray(s.SETTINGS_SIZE)
    map_name = b"levels\\test\\bloodgulch\\bloodgulch"
    raw[0x24:0x24 + len(map_name)] = map_name
    raw[0xA4:0xA4 + 12] = "Slayer".encode("utf-16-le")
    struct.pack_into("<i", raw, 0xBC, 2)
    raw[0x10D:0x110] = bytes([1, 2, 0])
    struct.pack_into("<h", raw, 0x112, 2)
    for i in range(128):
        raw[s.MACHINE_OFFSET + i * 68 + 64] = 255
        raw[s.PLAYER_OFFSET + i * 32 + 28:s.PLAYER_OFFSET + i * 32 + 32] = bytes([255] * 4)
    raw[s.MACHINE_OFFSET + 64] = 0
    raw[s.MACHINE_OFFSET + machine * 68 + 64] = machine
    if with_player:
        struct.pack_into("<h", raw, s.PLAYER_COUNT_OFFSET, 1)
        raw[s.PLAYER_OFFSET:s.PLAYER_OFFSET + 10] = "Spike".encode("utf-16-le")
        raw[s.PLAYER_OFFSET + 28:s.PLAYER_OFFSET + 32] = bytes([machine, 0, 0, 0])
    return bytes(raw)


def fragments(raw):
    return [struct.pack("!HHH", len(raw), i, len(raw[i:i + s.FRAGMENT_SIZE]))
            + raw[i:i + s.FRAGMENT_SIZE].ljust(s.FRAGMENT_SIZE, b"\0")
            for i in range(0, len(raw), s.FRAGMENT_SIZE)]


class SessionCodecTests(unittest.TestCase):
    def test_join_exact_wire_shape(self):
        packet = s.encode_join("DCE", bytes(range(16)))
        self.assertEqual(len(packet), 350)
        self.assertEqual(packet[:9], bytes.fromhex("15ec01004400430045"))
        self.assertEqual(packet[67:83], bytes(range(16)))
        self.assertEqual(packet[83:115], b"0" * 32)
        self.assertEqual(packet[115:-1], bytes(234))
        self.assertEqual(packet[-1], 12)

    def test_join_token_and_names_checked(self):
        for name, token in [("", bytes(16)), ("x" * 32, bytes(16)), ("a\n", bytes(16)), ("x", bytes(15))]:
            with self.assertRaises(ValueError):
                s.encode_join(name, token)

    def test_settings_request_padding_absent(self):
        packet = s.encode_settings_request("DCE", 1)
        self.assertEqual(len(packet), 69)
        self.assertEqual(packet[-2:], bytes([1, 15]))

    def test_player_request_uses_network_short_order(self):
        packet = s.encode_player("Spike", 7)
        self.assertEqual(len(packet), 36)
        self.assertEqual(packet[-9:], bytes.fromhex("0000ffff0700ffff0d"))

    def test_machine_index_bounds(self):
        for machine in [-1, 128]:
            with self.assertRaises(ValueError):
                s.encode_settings_request("DCE", machine)
            with self.assertRaises(ValueError):
                s.encode_player("DCE", machine)

    def test_tcp_split_every_byte_and_coalescing(self):
        frames = s.frame(4, struct.pack("!Ih", 123, 1)) + s.frame(7, struct.pack("!h", 2))
        expected = [(4, struct.pack("!Ih", 123, 1)), (7, struct.pack("!h", 2))]
        decoder = s.StreamDecoder()
        self.assertEqual([item for byte in frames for item in decoder.feed(bytes([byte]))], expected)
        self.assertEqual(s.StreamDecoder().feed(frames), expected)

    def test_bad_headers_codec_kind_and_buffer(self):
        for packet in [bytes.fromhex("000c"), bytes.fromhex("005d"),
                       bytes.fromhex("004c0204"), bytes.fromhex("004c0123"), bytes(65537)]:
            with self.assertRaises(s.PacketError):
                s.StreamDecoder().feed(packet)

    def test_distributed_extension_is_opaque_not_packet_codec(self):
        packet = struct.pack("!H", (8 << 4) | 8) + bytes([99, 1, 0, 0, 0, 0])
        self.assertEqual(s.StreamDecoder().feed(packet), [(-1, packet[2:])])
        with self.assertRaises(s.PacketError):
            s.StreamDecoder().feed(struct.pack("!H", (4 << 4) | 8) + bytes(2))

    def test_four_settings_fragments(self):
        raw = settings_record(with_player=True)
        assembler = s.SettingsAssembler()
        pieces = fragments(raw)
        self.assertEqual(len(pieces), 4)
        for piece in pieces[:-1]:
            self.assertIsNone(assembler.accept(piece))
        self.assertEqual(assembler.accept(pieces[-1]), raw)
        self.assertEqual(assembler.fragments, 4)
        self.assertEqual(len(s.frame(6, pieces[0])), 3594)

    def test_settings_offset_zero_restarts_record(self):
        pieces = fragments(settings_record())
        assembler = s.SettingsAssembler()
        assembler.accept(pieces[0])
        assembler.accept(pieces[0])
        for piece in pieces[1:]:
            result = assembler.accept(piece)
        self.assertEqual(result, settings_record())

    def test_settings_fragment_invalid_order_and_lengths(self):
        piece = fragments(settings_record())[0]
        for malformed in [piece[:-1], struct.pack("!HHH", 1, 0, 1) + piece[6:],
                          struct.pack("!HHH", s.SETTINGS_SIZE, 1, 1) + piece[6:],
                          struct.pack("!HHH", s.SETTINGS_SIZE, 0, 0) + piece[6:],
                          struct.pack("!HHH", s.SETTINGS_SIZE, 0, 3585) + piece[6:]]:
            with self.assertRaises(s.PacketError):
                s.SettingsAssembler().accept(malformed)

    def test_settings_decode_roster(self):
        result = s.decode_settings(settings_record(with_player=True), 1)
        self.assertEqual(result["map_name"], "levels\\test\\bloodgulch\\bloodgulch")
        self.assertEqual(result["variant_name"], "Slayer")
        self.assertEqual(result["players"], 1)
        self.assertEqual(result["roster"], [{"name": "Spike", "machine": 1, "controller": 0, "team": 0, "slot": 0}])

    def test_settings_refuse_missing_machine_and_false_counts(self):
        with self.assertRaises(s.PacketError):
            s.decode_settings(settings_record(), 2)
        raw = bytearray(settings_record())
        struct.pack_into("<h", raw, s.PLAYER_COUNT_OFFSET, 1)
        with self.assertRaises(s.PacketError):
            s.decode_settings(bytes(raw), 1)

    def test_settings_refuse_bad_roster_slot(self):
        raw = bytearray(settings_record(with_player=True))
        raw[s.PLAYER_OFFSET + 31] = 5
        with self.assertRaises(s.PacketError):
            s.decode_settings(bytes(raw), 1)

    def test_nonlocal_and_unbounded_requests_refused_before_socket(self):
        for options in [{"host": "192.0.2.1"}, {"host": "::1"}, {"port": 0},
                        {"timeout": 0}, {"timeout": 31}, {"synthetic_start": True, "bad_token": True}]:
            with self.assertRaises(ValueError):
                s.run_session(**options)


class SessionFlowTests(unittest.TestCase):
    """Actual loopback TCP with a synthetic server; not OpenCE evidence."""

    def run_server(self, script, **options):
        errors = []
        with socket.socket() as listener:
            listener.bind(("127.0.0.1", 0))
            listener.listen()
            listener.settimeout(3)

            def server():
                try:
                    with listener.accept()[0] as peer:
                        peer.settimeout(3)
                        script(peer)
                except BaseException as exc:
                    errors.append(exc)

            worker = threading.Thread(target=server, daemon=True)
            worker.start()
            try:
                with patch.object(s, "discover_for_join", return_value=({"network_version": 42}, bytes(16))):
                    result = s.run_session(port=listener.getsockname()[1], timeout=2, **options)
            finally:
                worker.join(3)
            self.assertFalse(worker.is_alive(), "synthetic peer must finish")
            if errors:
                raise errors[0]
        return result

    @staticmethod
    def receive(peer):
        decoder = s.StreamDecoder()
        messages = []
        while not messages:
            chunk = peer.recv(1)  # exercise segmentation without overreading
            if not chunk:
                raise AssertionError("client closed before expected message")
            messages.extend(decoder.feed(chunk))
        return messages[0]

    def send_settings(self, peer, players=False):
        for piece in fragments(settings_record(with_player=players)):
            packet = s.frame(6, piece)
            peer.sendall(packet[:1])
            peer.sendall(packet[1:])

    def test_admission_settings_then_graceful_exit(self):
        def script(peer):
            self.assertEqual(self.receive(peer)[0], 12)
            peer.sendall(s.frame(4, struct.pack("!Ih", 456, 1)))
            self.assertEqual(self.receive(peer)[0], 15)
            self.send_settings(peer)
            self.assertEqual(self.receive(peer)[0], 18)

        result = self.run_server(script)
        self.assertEqual(result["event"], "admitted_with_settings")
        self.assertFalse(result["gameplay_proven"])
        self.assertEqual(result["bytes_sent"], 427)
        self.assertEqual(result["bytes_received"], 14386)

    def test_start_waits_for_roster_then_marks_synthetic(self):
        def script(peer):
            self.assertEqual(self.receive(peer)[0], 12)
            peer.sendall(s.frame(4, struct.pack("!Ih", 456, 1)))
            self.assertEqual(self.receive(peer)[0], 15)
            self.send_settings(peer)
            self.assertEqual(self.receive(peer)[0], 13)
            self.send_settings(peer, players=True)
            self.assertEqual(self.receive(peer)[0], 19)
            self.assertEqual(self.receive(peer), (17, bytes([0, 1])))
            peer.sendall(s.frame(7, bytes(2)) + s.frame(8, bytes(2)))
            self.assertEqual(peer.recv(1), b"")  # never CLIENT_LOADED

        result = self.run_server(script, synthetic_start=True)
        self.assertEqual(result["event"], "begin_game_received")
        self.assertTrue(result["synthetic_readiness"])
        self.assertFalse(result["client_loaded_sent"])
        self.assertFalse(result["gameplay_proven"])
        self.assertEqual(result["bytes_sent"], 721)

    def test_bad_token_rejection(self):
        def script(peer):
            kind, payload = self.receive(peer)
            self.assertEqual(kind, 12)
            self.assertEqual(payload[64], 255)
            peer.sendall(s.frame(5, struct.pack("!h", 2)))

        result = self.run_server(script, bad_token=True)
        self.assertEqual(result["event"], "machine_rejected")
        self.assertEqual(result["rejection_reason"], 2)
        self.assertFalse(result["machine_accepted"])


if __name__ == "__main__":
    unittest.main()
