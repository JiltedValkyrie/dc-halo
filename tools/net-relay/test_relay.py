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

    async def test_two_nats_full_exchange_changes_only_the_channel(self):
        public = await self.joined()
        hello = game(1, 1, 0, 33)
        self.guest.send(hello, public)
        data, source = await self.get(self.host)
        self.assertEqual(source, self.hello)
        self.assertEqual(data, hello[:3]+b'\x01'+hello[4:])  # the host tells guests apart by this
        welcome = game(2, 77, 1, 30)
        self.host.send(welcome, source)  # channel 0: the only guest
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
        self.assertEqual(self.relay.allocations[ID].joined, {})

    async def test_join_token_single_use_and_expiring(self):
        _, public = await self.allocated()
        self.relay.join(ID, JOIN_TOKEN)
        self.guest.send(R.GUEST_MAGIC+bytes.fromhex(JOIN_TOKEN), public)
        await asyncio.sleep(.02)
        second = await self.player()
        second.send(R.GUEST_MAGIC+bytes.fromhex(JOIN_TOKEN), public)
        await asyncio.sleep(.02)
        allocation = self.relay.allocations[ID]
        self.assertEqual(list(allocation.joined), [self.addr(self.guest)])
        self.relay.join(ID, 'cc'*16)
        self.clock.now += R.JOIN_SECONDS+1
        allocation.host_seen = allocation.joined[self.addr(self.guest)].seen = self.clock.now
        self.relay.sweep()
        self.assertNotIn(bytes.fromhex('cc'*16), self.relay.joins)
        second.send(R.GUEST_MAGIC+bytes.fromhex('cc'*16), public)
        await asyncio.sleep(.02)
        self.assertEqual(list(allocation.joined), [self.addr(self.guest)])

    async def guests(self, count):
        """Admitted guests, each from its own game socket, each with its own token."""
        _, public = await self.allocated()
        out = []
        for k in range(count):
            player = await self.player()
            token = '%02x' % (k+1)*16
            self.relay.join(ID, token)
            player.send(R.GUEST_MAGIC+bytes.fromhex(token), public)
            out.append(player)
        await asyncio.sleep(.03)
        return public, out

    async def test_seven_guests_each_reach_the_host_on_their_own_channel(self):
        public, guests = await self.guests(R.MAX_GUESTS)
        allocation = self.relay.allocations[ID]
        self.assertEqual(len(allocation.joined), R.MAX_GUESTS)
        channels = []
        for k, player in enumerate(guests):
            player.send(game(1, k+1, 0, 33), public)
            data, source = await self.get(self.host)
            self.assertEqual(source, self.hello)
            channels.append(data[3])
            self.assertEqual(data[:3]+b'\0'+data[4:], game(1, k+1, 0, 33))
        self.assertEqual(len(set(channels)), R.MAX_GUESTS)
        self.assertNotIn(0, channels)
        # The host picks a guest by channel; only that guest gets it, and the byte is cleared.
        for k, player in reversed(list(enumerate(guests))):
            packet = game(2, 100+k, k+1, 30)
            self.host.send(packet[:3]+bytes([channels[k]])+packet[4:], self.hello)
            self.assertEqual(await self.get(player), (packet, public))
        for player in guests:
            self.assertTrue(player.received.empty())
            self.assertEqual(player.blocked, 0)

    async def test_eighth_guest_refused(self):
        public, guests = await self.guests(R.MAX_GUESTS+1)
        allocation = self.relay.allocations[ID]
        self.assertEqual(len(allocation.joined), R.MAX_GUESTS)
        self.assertNotIn(self.addr(guests[-1]), allocation.joined)
        before = allocation.guest_frames
        guests[-1].send(game(), public)
        await asyncio.sleep(.02)
        self.assertEqual(allocation.guest_frames, before)

    async def test_channel_zero_is_refused_with_two_guests(self):
        public, guests = await self.guests(2)
        for player in guests:
            player.send(game(1, 1, 0, 33), public)
            await self.get(self.host)
        before = self.relay.allocations[ID].refused
        self.host.send(game(2, 1, 1, 30), self.hello)  # whose? never guess
        await self.silent(guests[0])
        self.assertTrue(guests[1].received.empty())
        self.assertEqual(self.relay.allocations[ID].refused, before+1)

    async def test_unknown_channel_refused(self):
        public, guests = await self.guests(1)
        guests[0].send(game(1, 1, 0, 33), public)
        await self.get(self.host)
        packet = game(2, 1, 1, 30)
        self.host.send(packet[:3]+b'\x09'+packet[4:], self.hello)
        await self.silent(guests[0])

    async def test_a_guest_leaving_keeps_the_others_and_never_reuses_a_channel_soon(self):
        public, guests = await self.guests(3)
        allocation = self.relay.allocations[ID]
        gone = allocation.joined[self.addr(guests[0])]
        self.clock.now += R.GUEST_SILENCE
        allocation.host_seen = self.clock.now
        for player in guests[1:]:
            allocation.joined[self.addr(player)].seen = self.clock.now
        self.relay.sweep()
        self.assertEqual(len(allocation.joined), 2)
        self.assertNotIn(gone.channel, allocation.channels)
        # A late packet for the guest who left reaches nobody.
        packet = game(2, 1, 1, 30)
        self.host.send(packet[:3]+bytes([gone.channel])+packet[4:], self.hello)
        await self.silent(guests[1])
        self.assertTrue(guests[2].received.empty())
        # The next guest gets a fresh channel.
        late = await self.player()
        self.relay.join(ID, 'dd'*16)
        late.send(R.GUEST_MAGIC+bytes.fromhex('dd'*16), public)
        await asyncio.sleep(.02)
        self.assertNotEqual(allocation.joined[self.addr(late)].channel, gone.channel)

    async def test_a_guest_that_closed_its_port_leaves_the_others_heard(self):   # #78: Windows reported the ICMP unreachable as a reset that ended the allocation's reading
        public, guests = await self.guests(3)
        allocation = self.relay.allocations[ID]
        gone = allocation.joined[self.addr(guests[0])]
        guests[0].send(game(2, 1, 0, 200), public)   # its bytes let the relay forward to it (the unproven cap)
        await self.get(self.host)
        guests[0].transport.close()
        await asyncio.sleep(.02)
        packet = game(2, 1, 1, 30)
        for _ in range(3):   # the host still sends to the guest that quit: its port is closed
            self.host.send(packet[:3]+bytes([gone.channel])+packet[4:], self.hello)
            await asyncio.sleep(.02)
        while not self.host.received.empty():
            self.host.received.get_nowait()
        for seq, player in enumerate(guests[1:], 5):
            player.send(game(2, seq, 0, 30), public)
            data, _ = await self.get(self.host)
            self.assertEqual(data[3], allocation.joined[self.addr(player)].channel)

    async def test_channels_rotate_past_255_without_zero(self):
        _, _ = await self.allocated()
        allocation = self.relay.allocations[ID]
        seen = set()
        for k in range(600):
            guest = allocation.admit(('127.0.0.1', 30000+k), self.clock.now)
            seen.add(guest.channel)
            allocation.remove(guest)
        self.assertEqual(seen, set(range(1, 256)))

    async def test_each_guest_has_its_own_rate_and_proof(self):
        public, guests = await self.guests(2)
        allocation = self.relay.allocations[ID]
        first, second = (allocation.joined[self.addr(p)] for p in guests)
        self.assertIsNot(first.to_host, second.to_host)
        guests[0].send(game(1, 1, 0, 33), public)
        await self.get(self.host)
        packet = game(2, 9, 1, 30)
        self.host.send(packet[:3]+bytes([first.channel])+packet[4:], self.hello)
        await self.get(guests[0])
        guests[0].send(game(7, 2, 9, 40), public)
        await self.get(self.host)
        self.assertTrue(first.proved)
        self.assertFalse(second.proved)
        self.assertEqual(second.host_bytes_session, 0)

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
        self.assertTrue(self.relay.allocations[ID].joined[self.addr(self.guest)].proved)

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
        self.assertEqual(allocation.joined, {})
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

    async def test_valid_token_cannot_take_a_live_host(self):
        await self.allocated()
        moved = await self.player()
        moved.send(R.HOST_MAGIC+bytes.fromhex(HOST_TOKEN), self.hello)
        await asyncio.sleep(.02)
        self.assertEqual(self.relay.allocations[ID].host, self.addr(self.host))
        self.assertEqual(self.relay.by_host[self.addr(self.host)], self.relay.allocations[ID])
        self.assertNotIn(self.addr(moved), self.relay.by_host)
        # A refused hello must not count as the host being alive.
        seen = self.relay.allocations[ID].host_seen
        self.clock.now += R.HOST_MOVE_SILENCE
        moved.send(R.HOST_MAGIC+bytes.fromhex(HOST_TOKEN), self.hello)
        await asyncio.sleep(.02)
        self.assertEqual(self.relay.allocations[ID].host_seen, seen)
        self.assertEqual(self.relay.allocations[ID].host, self.addr(self.host))

    async def test_nat_rebinding_moves_host_only_with_token_after_silence(self):
        await self.allocated()
        moved = await self.player()
        self.clock.now += R.HOST_MOVE_SILENCE+1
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
