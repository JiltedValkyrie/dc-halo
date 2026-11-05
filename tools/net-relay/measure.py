"""Measure gateway and relay memory and CPU per lease with synthetic match-rate traffic.

Run on Linux as a user who may spawn the helper:
  HALO_GATEWAY_BINARY=<helper> python3 measure.py 2 4 8 16
Each guest sends 30 INPUT-sized and receives 30 SNAP-sized frames a second through real
libslirp, the real WebSocket path and the real relay. Nothing leaves loopback and eth0.
"""
import asyncio
import base64
import json
import os
import resource
import socket
import struct
import subprocess
import sys
import time

here = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [here, os.path.join(here, '../browser-test/gateway')]
os.environ.setdefault('HALO_GATEWAY_MAX_LEASES', '250')
import relay as R
from server import GatewayServer, now_ms
from test_catalog import PUBLIC
from test_gateway import MAC, udp

SECRET = 'm'*40
SECONDS = 15
TICK = resource.getpagesize()
HZ = os.sysconf('SC_CLK_TCK')


def usage(pid):
    fields = open(f'/proc/{pid}/stat').read().rsplit(')', 1)[1].split()
    return (int(fields[11])+int(fields[12]))/HZ, int(fields[21])*TICK/1024**2 and int(open(f'/proc/{pid}/statm').read().split()[1])*TICK/1024**2


def tree(pid):
    kids = subprocess.run(['pgrep', '-P', str(pid)], capture_output=True, text=True).stdout.split()
    return [pid, *map(int, kids)]


class Echo(asyncio.DatagramProtocol):
    def connection_made(self, transport):
        self.transport = transport

    def datagram_received(self, data, addr):
        self.transport.sendto(b'DN'+b'x'*198, addr)


async def guest(port, session, address, stop):
    headers = {'x-halo-bridge-key': SECRET, 'x-halo-session': session, 'x-halo-session-expires': str(now_ms()+600000)}

    async def post():
        r, w = await asyncio.open_connection('127.0.0.1', port)
        w.write(('POST /api/guest-network HTTP/1.1\r\nX-Halo-Guest-Role: join\r\nContent-Length: 0\r\n'+''.join(f'{k}: {v}\r\n' for k, v in headers.items())+'\r\n').encode())
        data = await r.read()
        w.close()
        return json.loads(data.split(b'\r\n\r\n', 1)[1])
    lease = await post()
    r, w = await asyncio.open_connection('127.0.0.1', port, limit=1 << 20)
    w.write((f'GET {lease["websocketPath"]} HTTP/1.1\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: {base64.b64encode(b"0123456789abcdef").decode()}\r\n'+''.join(f'{k}: {v}\r\n' for k, v in headers.items())+'\r\n').encode())
    await r.readuntil(b'\r\n\r\n')
    me = lease['guestIPv4']
    counts = dict(sent=0, received=0)

    def send(frame):
        w.write(bytes([0x82, 0x80 | 126 if len(frame) >= 126 else 0x80 | len(frame)])+(struct.pack('!H', len(frame)) if len(frame) >= 126 else b'')+b'\0\0\0\0'+frame)

    async def reader():
        while True:
            head = await r.readexactly(2)
            size = head[1] & 127
            if size == 126:
                size = struct.unpack('!H', await r.readexactly(2))[0]
            data = await r.readexactly(size)
            if head[0] & 15 == 9:
                w.write(b'\x8a\x80\0\0\0\0')
            elif head[0] & 15 == 2:
                if data[12:14] == b'\x08\x06' and struct.unpack('!H', data[20:22])[0] == 1:
                    send(data[6:12]+MAC+b'\x08\x06'+struct.pack('!HHBBH', 1, 0x800, 6, 4, 2)+MAC+data[38:42]+data[22:32])
                else:
                    counts['received'] += 1
    task = asyncio.create_task(reader())
    frame = udp(me, address[0], 5151, address[1], b'DN'+b'y'*60)
    next_at = time.monotonic()
    while not stop.is_set():
        send(frame)
        counts['sent'] += 1
        next_at += 1/30
        await asyncio.sleep(max(0, next_at-time.monotonic()))
    task.cancel()
    w.close()
    return counts


async def gateway_run(count, address):
    loop = asyncio.get_running_loop()
    echo, _ = await loop.create_datagram_endpoint(Echo, local_addr=(address, 0))
    port = echo.get_extra_info('sockname')[1]
    server = GatewayServer(os.environ['HALO_GATEWAY_BINARY'], SECRET, directory_host='directory.fixture.invalid',
                           directory_ip='192.0.2.1', directory_verify_key=PUBLIC, test_destination=f'{address}:{port}')
    listener = await asyncio.start_server(server.handle, '127.0.0.1', 0, limit=8192)
    gate = listener.sockets[0].getsockname()[1]
    stop = asyncio.Event()
    tasks = [asyncio.create_task(guest(gate, f'{i:064x}', (address, port), stop)) for i in range(count)]
    await asyncio.sleep(3)
    helpers = [lease.process.pid for lease in server.leases.values()]
    start_cpu = sum(usage(pid)[0] for pid in helpers)
    start_self = sum(os.times()[:2])
    await asyncio.sleep(SECONDS)
    helper_cpu = sum(usage(pid)[0] for pid in helpers)-start_cpu
    process_cpu = sum(os.times()[:2])-start_self
    rss = sum(usage(pid)[1] for pid in helpers)
    stop.set()
    counts = await asyncio.gather(*tasks)
    listener.close()
    await server.shutdown()
    echo.close()
    return dict(leases=count, helper_rss_mb_each=round(rss/count, 1), helper_cpu_pct_each=round(100*helper_cpu/SECONDS/count, 2),
                python_incl_load_client_cpu_pct=round(100*process_cpu/SECONDS, 1),
                sent=sum(c['sent'] for c in counts), received=sum(c['received'] for c in counts))


async def relay_run(count):
    relay = R.Relay(0, 26000, 64, None, '127.0.0.1')
    await relay.start()
    loop = asyncio.get_running_loop()
    pairs = []

    class Peer(asyncio.DatagramProtocol):
        def __init__(self):
            self.received = 0

        def connection_made(self, transport):
            self.transport = transport

        def datagram_received(self, data, addr):
            self.received += 1
    # Run the relay alone in a child so its CPU is not mixed with the load generator's.
    for index in range(count):
        host_t, host = await loop.create_datagram_endpoint(Peer, local_addr=('127.0.0.1', 0))
        guest_t, peer = await loop.create_datagram_endpoint(Peer, local_addr=('127.0.0.1', 0))
        token, join = f'{index:032x}', f'{index+1000:032x}'
        identity = f'{index:016x}'
        port = await relay.allocate(identity, identity, token)
        host_t.sendto(R.HOST_MAGIC+bytes.fromhex(token), ('127.0.0.1', relay.hello_port))
        await asyncio.sleep(.01)
        relay.join(identity, join)
        guest_t.sendto(R.GUEST_MAGIC+bytes.fromhex(join), ('127.0.0.1', port))
        pairs.append((host_t, guest_t, port, host, peer))
    await asyncio.sleep(.05)
    snap, inp = b'DN'+b'\x08'*198, b'DN'+b'\x08'*60
    start = sum(os.times()[:2])
    end = time.monotonic()+SECONDS
    next_at = time.monotonic()
    while time.monotonic() < end:
        for host_t, guest_t, port, _, _ in pairs:
            guest_t.sendto(inp, ('127.0.0.1', port))
            host_t.sendto(snap, ('127.0.0.1', relay.hello_port))
        next_at += 1/30
        await asyncio.sleep(max(0, next_at-time.monotonic()))
    cpu = sum(os.times()[:2])-start
    received = sum(p[3].received+p[4].received for p in pairs)
    await relay.stop()
    for pair in pairs:
        pair[0].close()
        pair[1].close()
    rss = int(open('/proc/self/statm').read().split()[1])*TICK/1024**2
    return dict(pairs=count, relay_plus_load_cpu_pct=round(100*cpu/SECONDS, 1), process_rss_mb=round(rss, 1), delivered=received,
                expected=count*2*30*SECONDS)


def main():
    address = subprocess.check_output(['hostname', '-I'], text=True).split()[0]
    for count in map(int, sys.argv[1:]):  # Gateway.
        print(json.dumps(asyncio.run(gateway_run(count, address))), flush=True)
    for count in (1, 4, 8, 16):
        print(json.dumps(asyncio.run(relay_run(count))), flush=True)


if __name__ == '__main__':
    main()
