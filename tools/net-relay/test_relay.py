"""Relay tests with real UDP sockets and a simulated port-restricted NAT per player."""
import asyncio
import json
import os
import socket
import struct
import tempfile
import unittest

import relay as R

KEY = '0123456789abcdef'
ID = 'fedcba9876543210'
HOST_TOKEN = 'aa'*16
JOIN_TOKEN = 'bb'*16


def game(kind=1, seq=1, ack=0, size=10):
    return b'DN'+bytes([kind, 0])+struct.pack('<HHH', seq, ack, 0)+b'x'*(size-10)


class Player(asyncio.DatagramProtocol):
    """Game socket behind a port-restricted NAT: only contacted tuples can answer."""

    def __init__(self):
        self.contacted, self.received, self.blocked = set(), asyncio.Queue(), 0

    def connection_made(self, transport):
        self.transport = transport

    def datagram_received(self, data, addr):
        if addr in self.contacted:
            self.received.put_nowait((data, addr))
        else:
            self.blocked += 1

    def send(self, data, addr):
        self.contacted.add(addr)
        self.transport.sendto(data, addr)


class Clock:
    now = 1000.0

    def __call__(self):
        return self.now


class RelayTests(unittest.IsolatedAsyncioTestCase):
    async def asyncSetUp(self):
        self.loop = asyncio.get_running_loop()
        self.directory = await self.player()
        self.clock = Clock()
        self.relay = R.Relay(0, 25400, 8, self.addr(self.directory), '127.0.0.1', clock=self.clock)
        await self.relay.start()
        self.hello = ('127.0.0.1', self.relay.hello_port)
        self.addCleanup(self.close_sweeper)
        self.host = await self.player()
        self.guest = await self.player()

    async def asyncTearDown(self):
        await self.relay.stop()
        await asyncio.sleep(.01)

    def close_sweeper(self):
        self.relay.sweeper.cancel()

    async def player(self):
        transport, protocol = await self.loop.create_datagram_endpoint(Player, local_addr=('127.0.0.1', 0))
        self.addCleanup(transport.close)
        return protocol

    @staticmethod
    def addr(player):
        return player.transport.get_extra_info('sockname')

    async def get(self, player, timeout=.5):
        return await asyncio.wait_for(player.received.get(), timeout)

    async def silent(self, player):
        with self.assertRaises(asyncio.TimeoutError):
            await asyncio.wait_for(player.received.get(), .08)

    async def allocated(self):
        port = await self.relay.allocate(KEY, ID, HOST_TOKEN)
        self.host.send(R.HOST_MAGIC+bytes.fromhex(HOST_TOKEN), self.hello)
        await asyncio.sleep(.02)
        return port, ('127.0.0.1', port)

    async def joined(self):
        port, public = await self.allocated()
        self.relay.join(ID, JOIN_TOKEN)
        self.guest.send(R.GUEST_MAGIC+bytes.fromhex(JOIN_TOKEN), public)
        await asyncio.sleep(.02)
        return public

    async def test_two_nats_full_exchange_unchanged_packets(self):
        public = await self.joined()
        hello = game(1, 1, 0, 33)
        self.guest.send(hello, public)
        data, source = await self.get(self.host)
        self.assertEqual((data, source), (hello, self.hello))
        welcome = game(2, 77, 1, 30)
        self.host.send(welcome, source)
        data, source = await self.get(self.guest)
        self.assertEqual((data, source), (welcome, public))
        self.assertEqual(self.host.blocked+self.guest.blocked, 0)

    async def test_host_nat_blocks_without_hello(self):
        await self.relay.allocate(KEY, ID, HOST_TOKEN)
        stranger = await self.player()
        stranger.transport.sendto(b'probe', self.addr(self.host))
        await asyncio.sleep(.02)
        self.assertEqual(self.host.blocked, 1)

    async def test_directory_proof_goes_through_real_socket(self):
        _, public = await self.allocated()
        challenge = R.DIR_MAGIC+bytes([R.KIND_CHALLENGE])+b'c'*112
        self.directory.send(challenge, public)
        data, source = await self.get(self.host)
        self.assertEqual((data, source), (challenge, self.hello))
        ack = R.DIR_MAGIC+bytes([R.KIND_ACK])+b'a'*112
        self.host.send(ack, source)
        data, source = await self.get(self.directory)
        self.assertEqual((data, source), (ack, public))

    async def test_negative_strangers_and_forgeries(self):
        _, public = await self.allocated()
        before = self.host.received.qsize()
        stranger = await self.player()
        for packet, target in ((game(), public), (R.GUEST_MAGIC+b'z'*16, public),
                               (R.HOST_MAGIC+b'z'*16, self.hello), (game(), self.hello),
                               (R.DIR_MAGIC+bytes([R.KIND_CHALLENGE])+b'c'*112, public),
                               (R.DIR_MAGIC+bytes([R.KIND_ACK])+b'a'*112, self.hello)):
            stranger.send(packet, target)
        await self.silent(stranger)
        self.assertEqual(self.host.received.qsize(), before)
        self.assertEqual(self.relay.allocations[ID].guest, None)

    async def test_join_token_single_use_expiring_and_one_guest(self):
        _, public = await self.allocated()
        self.relay.join(ID, JOIN_TOKEN)
        self.guest.send(R.GUEST_MAGIC+bytes.fromhex(JOIN_TOKEN), public)
        await asyncio.sleep(.02)
        second = await self.player()
        second.send(R.GUEST_MAGIC+bytes.fromhex(JOIN_TOKEN), public)
        await asyncio.sleep(.02)
        allocation = self.relay.allocations[ID]
        self.assertEqual(allocation.guest, self.addr(self.guest))
        self.relay.join(ID, 'cc'*16)
        second.send(R.GUEST_MAGIC+bytes.fromhex('cc'*16), public)
        await asyncio.sleep(.02)
        self.assertEqual(allocation.guest, self.addr(self.guest))
        self.clock.now += R.JOIN_SECONDS+1
        allocation.host_seen = allocation.guest_seen = self.clock.now
        self.relay.sweep()
        self.assertNotIn(bytes.fromhex('cc'*16), self.relay.joins)

    async def test_no_join_without_live_host(self):
        await self.relay.allocate(KEY, ID, HOST_TOKEN)
        with self.assertRaises(LookupError):
            self.relay.join(ID, JOIN_TOKEN)
        with self.assertRaises(LookupError):
            self.relay.join('1'*16, JOIN_TOKEN)

    async def test_no_amplification_before_guest_proves_receipt(self):
        public = await self.joined()
        self.guest.send(game(1, 1, 0, 33), public)
        _, relay_side = await self.get(self.host)
        sent = 0
        for sequence in range(40):
            self.host.send(game(8, sequence+100, 0, 200), relay_side)
        await asyncio.sleep(.05)
        while not self.guest.received.empty():
            sent += len(self.guest.received.get_nowait()[0])
        self.assertLessEqual(sent, 33*R.UNPROVEN_FACTOR+R.UNPROVEN_SLACK)
        self.assertGreater(self.relay.allocations[ID].dropped, 0)

    async def test_proof_lifts_cap(self):
        public = await self.joined()
        self.guest.send(game(1, 1, 0, 33), public)
        _, relay_side = await self.get(self.host)
        self.host.send(game(2, 100, 1, 30), relay_side)
        await self.get(self.guest)
        self.guest.send(game(7, 2, 100, 40), public)
        await self.get(self.host)
        self.assertTrue(self.relay.allocations[ID].proved)

    async def test_oversize_and_non_game_refused(self):
        public = await self.joined()
        self.guest.send(game(size=R.GAME_MAX+1), public)
        self.guest.send(b'not a game packet', public)
        await self.silent(self.host)
        self.assertEqual(self.relay.allocations[ID].refused, 2)

    async def test_rate_limit(self):
        bucket = R.Bucket(self.clock)
        self.assertEqual(sum(bucket.take(10) for _ in range(R.RATE_PACKETS+50)), R.RATE_PACKETS)
        self.clock.now += 1
        self.assertTrue(bucket.take(10))
        self.assertFalse(R.Bucket(self.clock).take(R.RATE_BYTES+1))

    async def test_total_byte_cap_closes(self):
        public = await self.joined()
        allocation = self.relay.allocations[ID]
        allocation.guest_bytes = R.TOTAL_BYTES
        self.guest.send(game(), public)
        await asyncio.sleep(.02)
        self.assertNotIn(ID, self.relay.allocations)
        self.assertEqual(self.relay.rows[-1]['close_reason'], 'capacity_bytes')

    async def test_silence_unbinds_guest_then_closes_host_with_clean_row(self):
        await self.joined()
        allocation = self.relay.allocations[ID]
        self.clock.now += R.GUEST_SILENCE
        allocation.host_seen = self.clock.now
        self.relay.sweep()
        self.assertIsNone(allocation.guest)
        self.clock.now += R.HOST_SILENCE
        self.relay.sweep()
        self.assertNotIn(ID, self.relay.allocations)
        row = self.relay.rows[-1]
        self.assertEqual((row['close_reason'], row['role']), ('host_silent', 'relay'))
        text = json.dumps(row)
        for private in (KEY, ID, '127.0.0.1', HOST_TOKEN):
            self.assertNotIn(private, text)

    async def test_owner_and_capacity_limits(self):
        await self.relay.allocate(KEY, ID, HOST_TOKEN)
        with self.assertRaises(PermissionError):
            await self.relay.allocate('1'*16, ID, 'dd'*16)
        with self.assertRaises(ValueError):
            await self.relay.allocate(KEY, 'bad', HOST_TOKEN)
        for index in range(R.MAX_PER_KEY-1):
            await self.relay.allocate(KEY, f'{index:016x}', 'ee'*16)
        with self.assertRaises(OverflowError):
            await self.relay.allocate(KEY, 'f'*16, 'ee'*16)

    async def test_nat_rebinding_moves_host_only_with_token(self):
        await self.allocated()
        moved = await self.player()
        moved.send(R.HOST_MAGIC+bytes.fromhex(HOST_TOKEN), self.hello)
        await asyncio.sleep(.02)
        self.assertEqual(self.relay.allocations[ID].host, self.addr(moved))
        self.assertNotIn(self.addr(self.host), self.relay.by_host)

    async def test_counters_file_is_bounded(self):
        with tempfile.TemporaryDirectory() as folder:
            self.relay.counter_file = os.path.join(folder, 'c.jsonl')
            for _ in range(2000):
                self.relay.record(dict(schema=1, pad='x'*100))
            self.assertLess(os.path.getsize(self.relay.counter_file), R.COUNTER_FILE_BYTES+200)
            self.assertLess(os.path.getsize(self.relay.counter_file+'.1'), R.COUNTER_FILE_BYTES+200)

    async def test_control_requires_key_and_is_json_only(self):
        server = await asyncio.start_server(R.Control(self.relay, 'k'*40).handle, '127.0.0.1', 0)
        port = server.sockets[0].getsockname()[1]

        async def post(key, body):
            reader, writer = await asyncio.open_connection('127.0.0.1', port)
            data = json.dumps(body).encode()
            writer.write(f'POST /alloc HTTP/1.1\r\nX-Relay-Key: {key}\r\nContent-Length: {len(data)}\r\n\r\n'.encode()+data)
            reply = await reader.read()
            writer.close()
            return int(reply.split(b' ')[1])
        self.assertEqual(await post('wrong', dict(key=KEY, id=ID, token=HOST_TOKEN)), 403)
        self.assertEqual(await post('k'*40, dict(key=KEY, id=ID)), 400)
        self.assertEqual(await post('k'*40, dict(key=KEY, id=ID, token=HOST_TOKEN)), 200)
        server.close()


if __name__ == '__main__':
    unittest.main()
