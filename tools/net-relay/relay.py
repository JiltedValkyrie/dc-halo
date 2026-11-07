"""DCE UDP relay. One host and up to 7 guests per allocation; no chosen destinations.

Host: after a signed directory PUT, sends HOST_MAGIC+token from its game socket to the
hello port every 10 s. That opens its NAT, and all host traffic then uses that one tuple.
Guest: after a signed directory join, sends GUEST_MAGIC+token from its game socket to the
allocation port. Every guest reaches the host from one relay tuple, so the relay stamps the
guest's channel into the game header's flags byte (offset 3) on the way in, and reads and
clears it on the way out. Channel 0 from the host goes to the only guest. Nothing else in a
game packet changes.
Directory challenge: arrives on the allocation port from one configured tuple, reaches the
host through the relay, and the ack leaves from the allocation port. The directory's
exact-tuple proof therefore still proves the real game socket answered.

Only the directory, on loopback with a shared key, creates allocations or join tokens.
Anything else is dropped without an answer, so the relay cannot be used as a reflector.
Counters hold numbers and fixed codes only. Payloads and addresses are never logged.
"""
import asyncio
import collections
import hmac
import json
import os
import re
import socket
import time

HOST_MAGIC = b'DCERLY1\0'
GUEST_MAGIC = b'DCERLY2\0'
HELLO_SIZE = 24
DIR_MAGIC = b'DCEDIR1\0'
DIR_SIZE = 121
KIND_CHALLENGE, KIND_ACK = 2, 3
GAME_MAX = 460           # NET_MAX_PAYLOAD 400 + session head, with room to spare.
MAX_GUESTS = 7
FLAGS_AT = 3
HOST_SILENCE = 60        # Host hellos every 10 s.
HOST_MOVE_SILENCE = 30   # A sniffed token must not take a live host's place: three missed hellos first.
GUEST_SILENCE = 20       # Game drop timer is 15 s.
TOKEN_SECONDS = 60
JOIN_SECONDS = 30
RATE_PACKETS = 256       # Per second, per guest, per direction. 30 Hz game traffic uses about 60.
RATE_BYTES = 64*1024     # 8 players at 30 Hz: about 10 KB/s to each guest.
TOTAL_BYTES = 2*1024**3  # Per allocation lifetime.
MAX_ALLOCATIONS = 64
MAX_PER_KEY = 4
COUNTER_ROWS = 64
COUNTER_FILE_BYTES = 64*1024
UNPROVEN_FACTOR = 2      # Host-to-guest bytes before the guest proves it receives.
UNPROVEN_SLACK = 512
CLOSE_CODES = {'host_silent': 11, 'capacity_bytes': 12, 'shutdown': 8, 'replaced': 13}


class Bucket:
    def __init__(self, clock):
        self.clock, self.at, self.packets, self.bytes = clock, clock(), RATE_PACKETS, RATE_BYTES

    def take(self, size):
        now = self.clock()
        elapsed, self.at = now-self.at, now
        self.packets = min(RATE_PACKETS, self.packets+elapsed*RATE_PACKETS)
        self.bytes = min(RATE_BYTES, self.bytes+elapsed*RATE_BYTES)
        if self.packets < 1 or self.bytes < size:
            return False
        self.packets -= 1
        self.bytes -= size
        return True


def game_packet(data):
    return 10 <= len(data) <= GAME_MAX and data[:2] == b'DN'


class Guest:
    """One admitted guest: its own limits and its own proof."""

    def __init__(self, clock, addr, channel, now):
        self.addr, self.channel, self.seen = addr, channel, now
        self.to_host = Bucket(clock)
        self.to_guest = Bucket(clock)
        self.proved = False
        self.host_seqs = collections.deque(maxlen=32)
        self.guest_bytes_session = self.host_bytes_session = 0


class Allocation:
    def __init__(self, relay, ordinal, key, identity, port, transport):
        self.relay, self.ordinal, self.key, self.identity = relay, ordinal, key, identity
        self.port, self.transport = port, transport
        self.host = None
        self.joined = {}         # Guest address -> Guest.
        self.channels = {}       # Channel -> Guest.
        self.next_channel = 1
        self.tokens = {}
        now = relay.clock()
        self.created = self.host_seen = now
        self.first_host = None
        self.guest_frames = self.guest_bytes = self.host_frames = self.host_bytes = 0
        self.refused = self.dropped = self.guests = self.challenges = self.acks = 0
        self.challenge_at = 0

    def admit(self, addr, now):
        """A channel not used lately, so a late packet for the last guest cannot reach the next."""
        while self.next_channel in self.channels:
            self.next_channel = self.next_channel % 255+1
        guest = Guest(self.relay.clock, addr, self.next_channel, now)
        self.next_channel = self.next_channel % 255+1
        self.joined[addr] = guest
        self.channels[guest.channel] = guest
        self.guests += 1
        return guest

    def remove(self, guest):
        self.joined.pop(guest.addr, None)
        self.channels.pop(guest.channel, None)

    def row(self, reason):
        now = self.relay.clock()
        return dict(schema=1, lease=self.ordinal, role='relay', connections=self.guests,
                    open_after_ms=int((self.first_host-self.created)*1000) if self.first_host else None,
                    connected_ms=int((now-self.first_host)*1000) if self.first_host else 0,
                    lifetime_ms=int((now-self.created)*1000), closed_ms=int(self.relay.wall()*1000),
                    close_reason=reason, close_code=CLOSE_CODES[reason],
                    to_gateway_frames=self.guest_frames, to_gateway_bytes=self.guest_bytes,
                    to_browser_frames=self.host_frames, to_browser_bytes=self.host_bytes,
                    heartbeat_pings=0, heartbeat_pongs=0, renewals=0, test_destination=False,
                    helper=dict(accepted=self.guest_frames+self.host_frames, refused=self.refused,
                                sent=self.guest_frames+self.host_frames, dropped=self.dropped,
                                maxrss_kib=0, failed=0, guests=self.guests,
                                challenges=self.challenges, acks=self.acks))


SIO_UDP_CONNRESET = 0x9800000C   # _WSAIOW(IOC_VENDOR, 12), mswsock.h


def udp_socket(bind, port):
    """A UDP socket that keeps reading after a send to a closed port. Windows reports the ICMP port unreachable as
    ConnectionResetError on the next receive, and the asyncio proactor stops reading that socket for good (Python 3.12
    proactor_events _ProactorDatagramTransport._loop_reading): one guest that quit made the allocation deaf to every
    other guest (#78). SIO_UDP_CONNRESET off (Python's socket.ioctl does not take it: WSAIoctl): no such error. Linux never
    reports it on an unconnected UDP socket."""
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        if os.name == 'nt':
            import ctypes
            off, returned = ctypes.c_uint32(0), ctypes.c_uint32(0)
            if ctypes.WinDLL('ws2_32').WSAIoctl(ctypes.c_size_t(sock.fileno()), ctypes.c_uint32(SIO_UDP_CONNRESET), ctypes.byref(off), 4,
                                                None, 0, ctypes.byref(returned), None, None) != 0:
                raise OSError('SIO_UDP_CONNRESET refused')
        sock.bind((bind, port))
        sock.setblocking(False)
    except OSError:
        sock.close()
        raise
    return sock


class Socket(asyncio.DatagramProtocol):
    def __init__(self, handle):
        self.handle = handle

    def datagram_received(self, data, addr):
        self.handle(data, addr)


class Relay:
    def __init__(self, hello_port=5400, first_port=5401, ports=64, directory_udp=None, bind='0.0.0.0',
                 counter_file=None, clock=time.monotonic, wall=time.time):
        self.hello_port, self.first_port, self.ports = hello_port, first_port, ports
        self.directory_udp, self.bind = directory_udp, bind
        self.counter_file, self.clock, self.wall = counter_file, clock, wall
        self.allocations, self.by_host, self.by_token = {}, {}, {}
        self.joins = {}
        self.ordinal = 0
        self.rows = collections.deque(maxlen=COUNTER_ROWS)
        self.hello = None

    async def start(self):
        loop = asyncio.get_running_loop()
        self.hello, _ = await loop.create_datagram_endpoint(lambda: Socket(self.on_hello), sock=udp_socket(self.bind, self.hello_port))
        self.hello_port = self.hello.get_extra_info('sockname')[1]
        self.sweeper = asyncio.create_task(self.sweep_forever())

    async def stop(self):
        self.sweeper.cancel()
        for allocation in list(self.allocations.values()):
            self.close(allocation, 'shutdown')
        self.hello.close()

    async def allocate(self, key, identity, token):
        if not re.fullmatch('[0-9a-f]{16}', key) or not re.fullmatch('[0-9a-f]{16}', identity) or not re.fullmatch('[0-9a-f]{32}', token):
            raise ValueError('invalid')
        allocation = self.allocations.get(identity)
        if allocation and allocation.key != key:
            raise PermissionError('owner')
        if not allocation:
            if len(self.allocations) >= MAX_ALLOCATIONS or sum(a.key == key for a in self.allocations.values()) >= MAX_PER_KEY:
                raise OverflowError('capacity')
            used = {a.port for a in self.allocations.values()}
            port = next((p for p in range(self.first_port, self.first_port+self.ports) if p not in used), None)
            if port is None:
                raise OverflowError('capacity')
            holder = {}
            loop = asyncio.get_running_loop()
            transport, _ = await loop.create_datagram_endpoint(lambda: Socket(lambda d, a: self.on_allocation(holder['a'], d, a)),
                                                               sock=udp_socket(self.bind, port))
            self.ordinal += 1
            allocation = holder['a'] = Allocation(self, self.ordinal, key, identity, transport.get_extra_info('sockname')[1], transport)
            self.allocations[identity] = allocation
        raw = bytes.fromhex(token)
        allocation.tokens[raw] = self.clock()+TOKEN_SECONDS
        self.by_token[raw] = allocation
        return allocation.port

    def join(self, identity, token):
        allocation = self.allocations.get(identity)
        if not allocation or not allocation.host or not re.fullmatch('[0-9a-f]{32}', token):
            raise LookupError('no_host')
        self.joins[bytes.fromhex(token)] = (identity, self.clock()+JOIN_SECONDS)
        return allocation.port

    def close(self, allocation, reason):
        self.allocations.pop(allocation.identity, None)
        if allocation.host:
            self.by_host.pop(allocation.host, None)
        for token in allocation.tokens:
            self.by_token.pop(token, None)
        allocation.transport.close()
        self.record(allocation.row(reason))

    def record(self, row):
        self.rows.append(row)
        if not self.counter_file:
            return
        try:
            if os.path.exists(self.counter_file) and os.path.getsize(self.counter_file) >= COUNTER_FILE_BYTES:
                os.replace(self.counter_file, self.counter_file+'.1')
            with open(self.counter_file, 'a', encoding='ascii') as out:
                out.write(json.dumps(row, separators=(',', ':'))+'\n')
        except OSError:
            pass

    def sweep(self):
        now = self.clock()
        for allocation in list(self.allocations.values()):
            for token, until in list(allocation.tokens.items()):
                if until <= now:
                    del allocation.tokens[token]
                    self.by_token.pop(token, None)
            for guest in list(allocation.joined.values()):
                if now-guest.seen >= GUEST_SILENCE:
                    allocation.remove(guest)
            if now-allocation.host_seen >= HOST_SILENCE:
                self.close(allocation, 'host_silent')
        for token, (_, until) in list(self.joins.items()):
            if until <= now:
                del self.joins[token]

    async def sweep_forever(self):
        while True:
            await asyncio.sleep(1)
            self.sweep()

    def on_hello(self, data, addr):
        if len(data) == HELLO_SIZE and data[:8] == HOST_MAGIC:
            allocation = self.by_token.get(data[8:])
            if allocation:
                other = self.by_host.get(addr)
                if other and other is not allocation:
                    return
                if allocation.host and allocation.host != addr:
                    if self.clock()-allocation.host_seen <= HOST_MOVE_SILENCE:
                        allocation.refused += 1
                        return
                    self.by_host.pop(allocation.host, None)  # NAT rebinding: the token holder moves.
                allocation.host = addr
                self.by_host[addr] = allocation
                allocation.host_seen = self.clock()
                if allocation.first_host is None:
                    allocation.first_host = allocation.host_seen
            return
        allocation = self.by_host.get(addr)
        if not allocation:
            return
        allocation.host_seen = self.clock()
        if len(data) == DIR_SIZE and data[:8] == DIR_MAGIC and data[8] == KIND_ACK:
            if self.directory_udp and allocation.challenge_at and self.clock()-allocation.challenge_at < 40 and allocation.acks < 1000:
                allocation.acks += 1
                allocation.transport.sendto(data, self.directory_udp)
            return
        if not game_packet(data):
            allocation.refused += 1
            return
        channel = data[FLAGS_AT]
        if channel:
            guest = allocation.channels.get(channel)
        else:
            guest = next(iter(allocation.joined.values())) if len(allocation.joined) == 1 else None
        if not guest:
            allocation.refused += 1
            return
        if not guest.proved and guest.host_bytes_session+len(data) > guest.guest_bytes_session*UNPROVEN_FACTOR+UNPROVEN_SLACK:
            allocation.dropped += 1
            return
        if not guest.to_guest.take(len(data)) or not self.budget(allocation, len(data)):
            allocation.dropped += 1
            return
        guest.host_seqs.append(data[4:6])
        allocation.host_frames += 1
        allocation.host_bytes += len(data)
        guest.host_bytes_session += len(data)
        allocation.transport.sendto(data[:FLAGS_AT]+b'\0'+data[FLAGS_AT+1:], guest.addr)

    def budget(self, allocation, size):
        if allocation.guest_bytes+allocation.host_bytes+size > TOTAL_BYTES:
            self.close(allocation, 'capacity_bytes')
            return False
        return True

    def on_allocation(self, allocation, data, addr):
        if self.allocations.get(allocation.identity) is not allocation:
            return
        if addr == self.directory_udp:
            if len(data) == DIR_SIZE and data[:8] == DIR_MAGIC and data[8] == KIND_CHALLENGE and allocation.host:
                allocation.challenges += 1
                allocation.challenge_at = self.clock()
                self.hello.sendto(data, allocation.host)
            return
        now = self.clock()
        guest = allocation.joined.get(addr)
        if len(data) == HELLO_SIZE and data[:8] == GUEST_MAGIC:
            if guest:
                guest.seen = now  # Repeat from an admitted guest holds its slot during its file check.
                return
            entry = self.joins.get(data[8:])
            if entry and entry[0] == allocation.identity and entry[1] > now and len(allocation.joined) < MAX_GUESTS:
                del self.joins[data[8:]]  # Single use.
                allocation.admit(addr, now)
            else:
                allocation.refused += 1
            return
        if not guest or not allocation.host or not game_packet(data):
            allocation.refused += 1
            return
        if not guest.to_host.take(len(data)) or not self.budget(allocation, len(data)):
            allocation.dropped += 1
            return
        guest.seen = now
        if not guest.proved and data[6:8] in guest.host_seqs:
            guest.proved = True  # Echoed a host sequence: this address really receives.
        allocation.guest_frames += 1
        allocation.guest_bytes += len(data)
        guest.guest_bytes_session += len(data)
        self.hello.sendto(data[:FLAGS_AT]+bytes([guest.channel])+data[FLAGS_AT+1:], allocation.host)


class Control:
    """Loopback HTTP for the directory only."""

    def __init__(self, relay, key):
        if len(key) < 32:
            raise ValueError('control key too short')
        self.relay, self.key = relay, key

    async def handle(self, reader, writer):
        status, value = 400, {'error': 'request'}
        try:
            head = await asyncio.wait_for(reader.readuntil(b'\r\n\r\n'), 2)
            if len(head) > 2048:
                raise ValueError
            lines = head.decode('ascii').split('\r\n')
            method, path, _ = lines[0].split(' ')
            headers = {k.strip().lower(): v.strip() for k, v in (line.split(':', 1) for line in lines[1:] if line)}
            if not hmac.compare_digest(headers.get('x-relay-key', ''), self.key):
                status, value = 403, {'error': 'forbidden'}
                raise ValueError
            length = int(headers.get('content-length', '0'))
            if length > 512:
                raise ValueError
            body = json.loads(await asyncio.wait_for(reader.readexactly(length), 2))
            if method == 'POST' and path == '/alloc':
                status, value = 200, {'port': await self.relay.allocate(body['key'], body['id'], body['token'])}
            elif method == 'POST' and path == '/join':
                status, value = 200, {'port': self.relay.join(body['id'], body['token'])}
            else:
                status, value = 404, {'error': 'route'}
        except PermissionError:
            status, value = 403, {'error': 'owner'}
        except OverflowError:
            status, value = 503, {'error': 'capacity'}
        except KeyError:
            pass
        except LookupError:
            status, value = 409, {'error': 'no_host'}
        except (ValueError, TypeError, UnicodeError, OSError, asyncio.TimeoutError, asyncio.IncompleteReadError, asyncio.LimitOverrunError):
            pass
        data = json.dumps(value).encode()
        try:
            writer.write(f'HTTP/1.1 {status} R\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: {len(data)}\r\n\r\n'.encode()+data)
            await writer.drain()
        except OSError:
            pass
        writer.close()


def tuple_of(text):
    host, _, port = text.partition(':')
    return host, int(port)


async def main():
    with open(os.environ['RELAY_CONTROL_KEY_FILE'], encoding='ascii') as file:
        key = file.read(257).strip()
    relay = Relay(int(os.environ.get('RELAY_HELLO_PORT', '5400')), int(os.environ.get('RELAY_FIRST_PORT', '5401')),
                  int(os.environ.get('RELAY_PORTS', '64')), tuple_of(os.environ['RELAY_DIRECTORY_UDP']),
                  counter_file=os.environ.get('RELAY_COUNTERS_FILE'))
    await relay.start()
    server = await asyncio.start_server(Control(relay, key).handle, '127.0.0.1', int(os.environ.get('RELAY_CONTROL_PORT', '18130')), limit=2048)
    print('relay listening', flush=True)
    async with server:
        await server.serve_forever()


if __name__ == '__main__':
    asyncio.run(main())
