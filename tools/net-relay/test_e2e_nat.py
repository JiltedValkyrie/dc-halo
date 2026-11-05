"""Real dce-directory plus real relay.py on loopback: a host with no port forward gets listed and a guest joins.
  DCE_DIRECTORY_BINARY=<binary> python3 test_e2e_nat.py
Host and guest apply port-restricted NAT: a datagram is accepted only from an address they sent to."""
import base64
import hashlib
import http.client
import json
import os
from pathlib import Path
import secrets
import socket
import subprocess
import sys
import tempfile
import time
import unittest

from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
from cryptography.hazmat.primitives.serialization import Encoding, PublicFormat

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE/'../browser-test/gateway')]
HTTP, UDP, CONTROL = 18217, 15399, 18230
# The directory only allows RFC1918 test exceptions, so this host's private address stands in for the public one.
probe = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
probe.connect(('192.0.2.1', 9))
ADDR = probe.getsockname()[0]


def pub(key):
    return key.public_key().public_bytes(Encoding.Raw, PublicFormat.Raw)


def kid(key):
    return hashlib.sha256(pub(key)).hexdigest()[:16]


class Nat:
    def __init__(self):
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.sock.bind((ADDR, 0))
        self.sock.settimeout(0.2)
        self.open, self.dropped = set(), 0

    def send(self, data, to):
        self.open.add(to)
        self.sock.sendto(data, to)

    def recv(self, seconds):
        end = time.time()+seconds
        while time.time() < end:
            try:
                data, addr = self.sock.recvfrom(2048)
            except TimeoutError:
                continue
            if addr in self.open:
                return data, addr
            self.dropped += 1
        return None, None


class E2E(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        d = Path(self.dir.name)
        self.master, self.host, self.guest = Ed25519PrivateKey.generate(), Ed25519PrivateKey.generate(), Ed25519PrivateKey.generate()
        seed = self.master.private_bytes_raw().hex()
        (d/'master.key').write_text(seed)
        (d/'approved.json').write_text(json.dumps([{'public_key': 'ed25519:'+pub(k).hex()} for k in (self.host, self.guest)]))
        (d/'relay.key').write_text('r'*40)
        for name in ('master.key', 'relay.key', 'approved.json'):
            os.chmod(d/name, 0o600)
        env = dict(os.environ, RELAY_CONTROL_KEY_FILE=str(d/'relay.key'), RELAY_DIRECTORY_UDP=f'{ADDR}:{UDP}', RELAY_CONTROL_PORT=str(CONTROL))
        self.relay = subprocess.Popen([sys.executable, str(HERE/'relay.py')], env=env, stdout=subprocess.DEVNULL)
        self.server = subprocess.Popen([os.environ['DCE_DIRECTORY_BINARY'], '--key', str(d/'master.key'), '--db', str(d/'n.db'), '--approvals', str(d/'approved.json'),
                                        '--listen', f'127.0.0.1:{HTTP}', '--udp-listen', f'{ADDR}:{UDP}', '--trusted-proxies', '127.0.0.1',
                                        '--allow-private-lan-cidr', ADDR+'/32',
                                        '--relay-control', f'http://127.0.0.1:{CONTROL}', '--relay-key-file', str(d/'relay.key'), '--relay-public-ip', ADDR],
                                       stdout=subprocess.DEVNULL, stderr=open(d/'dir.log', 'w'))
        time.sleep(1.5)
        if self.server.poll() is not None:
            self.fail((d/'dir.log').read_text()[-400:])

    def tearDown(self):
        self.server.terminate()
        self.relay.terminate()
        self.server.wait()
        self.relay.wait()
        self.dir.cleanup()

    def call(self, key, method, path, body=b''):
        ts, nonce = str(int(time.time())), secrets.token_hex(16)
        canonical = '\n'.join(['OpenCE-Master-v1', kid(self.master), method, path, ts, nonce, hashlib.sha256(body).hexdigest()])
        auth = f'OpenCE-Ed25519 keyid={kid(key)}, ts={ts}, nonce={nonce}, sig={base64.b64encode(key.sign(canonical.encode())).decode()}'
        return self.http(method, path, body, {'Authorization': auth})

    def http(self, method, path, body=b'', headers=None):
        c = http.client.HTTPConnection('127.0.0.1', HTTP, timeout=5)
        c.request(method, path, body, {'X-Forwarded-For': ADDR, 'X-Forwarded-Proto': 'https', **(headers or {})})
        r = c.getresponse()
        data = r.read()
        return r.status, json.loads(data) if data else None

    def ack(self, packet):
        head = b'DCEDIR1\0\x03'+packet[9:57]
        message = b'DCE-Directory-UDP-v1\n'+bytes.fromhex(kid(self.master))+head
        return head+self.host.sign(message)

    def test_no_port_forward(self):
        host, guest = Nat(), Nat()
        instance = secrets.token_hex(8)
        server_id = hashlib.sha256((kid(self.host)+instance).encode()).hexdigest()[:16]
        advert = {'protocol': 1, 'family': 'dce-net', 'network_version': 4, 'build': 1, 'map': 1, 'map_crc': 2, 'mode': 0, 'score': 25, 'players': 1,
                  'capacity': 2, 'flags': 0, 'name': 'T', 'sequence': 1, 'time': int(time.time()), 'instance': instance, 'game_port': 5150, 'relay': 1}
        status, reply = self.call(self.host, 'PUT', f'/v1/dce/servers/{server_id}', json.dumps(advert, separators=(',', ':')).encode())
        self.assertEqual(status, 202, reply)
        grant = reply['relay']
        # The game sends its hello only after the HTTPS reply, as here; the first probe may already be gone.
        hello = (grant['host'], grant['port'])
        host.send(b'DCERLY1\0'+bytes.fromhex(grant['token']), hello)
        packet, source = host.recv(8)
        self.assertIsNotNone(packet, 'challenge never reached a host with no port forward')
        self.assertEqual(source, hello)
        host.send(self.ack(packet), source)
        row = None
        for _ in range(30):
            _, listing = self.http('GET', '/v1/dce/servers?limit=16')
            if listing['servers']:
                row = listing['servers'][0]
                break
            time.sleep(0.2)
        self.assertIsNotNone(row, 'not listed after proof')
        self.assertNotEqual(row['endpoint']['port'], 5150)
        status, join = self.call(self.guest, 'PUT', f'/v1/dce/servers/{server_id}/join')
        self.assertEqual(status, 200, join)
        allocation = (join['host'], join['port'])
        self.assertEqual(join['port'], row['endpoint']['port'])
        guest.send(b'DCERLY2\0'+bytes.fromhex(join['token']), allocation)
        time.sleep(0.1)
        frame = b'DN'+bytes(14)
        guest.send(frame, allocation)
        data, source = host.recv(3)
        self.assertEqual(data, frame[:3]+b''+frame[4:])  # The relay stamps the guest's channel in the flags byte.
        self.assertEqual(source, hello)
        host.send(data+b'H', hello)
        data, source = guest.recv(3)
        self.assertEqual(data, frame+b'H')
        self.assertEqual(source, allocation)


    def test_browser_host_and_guest_through_real_helpers(self):
        """The live failure: a host forward made the relay answer loopback, and the game saw the gateway, not the relay."""
        from directory_catalog import control_snapshot
        from test_gateway import Guest, udp

        def udp_rows(frame):
            return frame[23] == 17 and len(frame) >= 42
        os.environ['HALO_GATEWAY_RELAY'] = f'{ADDR}:5400'
        self.addCleanup(os.environ.pop, 'HALO_GATEWAY_RELAY')
        host = Guest('host', 1, port=25151)
        guest = Guest('guest', 2, port=1, directory=('directory.fixture.invalid', '192.0.2.1'), control=True)
        for g in (host, guest):
            self.addCleanup(lambda g=g: (g.p.kill(), g.p.wait()))
            g.arp()
        instance = secrets.token_hex(8)
        server_id = hashlib.sha256((kid(self.host)+instance).encode()).hexdigest()[:16]
        advert = {'protocol': 1, 'family': 'dce-net', 'network_version': 4, 'build': 1, 'map': 1, 'map_crc': 2, 'mode': 0, 'score': 25, 'players': 1,
                  'capacity': 2, 'flags': 0, 'name': 'T', 'sequence': 1, 'time': int(time.time()), 'instance': instance, 'game_port': 5150, 'relay': 1}
        status, reply = self.call(self.host, 'PUT', f'/v1/dce/servers/{server_id}', json.dumps(advert, separators=(',', ':')).encode())
        self.assertEqual(status, 202, reply)
        token = bytes.fromhex(reply['relay']['token'])
        host.send(udp(host.addr, ADDR, 5150, 5400, b'DCERLY1\0'+token))
        frame = host.recv(lambda f: udp_rows(f) and f[34:36] == (5400).to_bytes(2, 'big'), timeout=8)
        self.assertEqual(socket.inet_ntoa(frame[26:30]), ADDR, 'game must see the relay as the sender')
        self.assertEqual(int.from_bytes(frame[36:38], 'big'), 5150)
        challenge = frame[42:42+121]
        self.assertEqual(challenge[:8], b'DCEDIR1\0')
        host.send(udp(host.addr, ADDR, 5150, 5400, self.ack(challenge)))
        row = None
        for _ in range(30):
            listing = self.http('GET', '/v1/dce/servers?limit=16')[1]
            if listing['servers']:
                row = listing['servers'][0]
                break
            time.sleep(.2)
        self.assertIsNotNone(row, 'not listed after the ack went back through the helper')
        allocation = row['endpoint']['port']
        os.write(guest.control, control_snapshot(1, [(ADDR, allocation, int(time.time())+30)]))
        time.sleep(.05)
        status, join = self.call(self.guest, 'PUT', f'/v1/dce/servers/{server_id}/join')
        self.assertEqual(status, 200, join)
        guest.send(udp(guest.addr, ADDR, 5151, allocation, b'DCERLY2\0'+bytes.fromhex(join['token'])))
        time.sleep(.1)
        hello = b'DN'+bytes(14)
        guest.send(udp(guest.addr, ADDR, 5151, allocation, hello))
        frame = host.recv(lambda f: udp_rows(f) and f[42:44] == b'DN', timeout=3)
        self.assertEqual(int.from_bytes(frame[34:36], 'big'), 5400)
        host.send(udp(host.addr, ADDR, 5150, 5400, hello+b'H'))
        frame = guest.recv(lambda f: udp_rows(f) and f[42:44] == b'DN', timeout=3)
        self.assertEqual((socket.inet_ntoa(frame[26:30]), int.from_bytes(frame[34:36], 'big')), (ADDR, allocation))


if __name__ == '__main__':
    unittest.main()
