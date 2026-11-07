"""Public sign-up: anyone can enroll a key, with limits. No email, no personal data, no addresses stored.

Caddy is the only caller and sets X-Halo-Client-IP. Reuses the gateway's EnrollmentRelay, so the
private operator API, its token and proof checks stay as they are. Routes:
  POST /v1/public-enrollment/config|challenge|register
Limits: requests per minute and new identities per day per address group (salted, RAM only), total new
identities per day (count only, on disk), refused list. IPv4 counts per address. IPv6 counts per /64
and per /48, since one customer can hold a whole /64 or /48. One device cannot be proven without
personal data: one key per VMU is the kit's behaviour, and these limits bound the rest. Every key
registered here is class "public": the directory holds those to their own small record and approval caps.
"""
import asyncio
from collections import deque
import datetime
import hashlib
import ipaddress
import json
import os
from pathlib import Path
import re
import secrets
import sys
import time

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '../gateway'))
from enrollment import EnrollmentError, EnrollmentRelay, key_id, valid_public

ROUTE = re.compile(r'/v1/public-enrollment/(config|challenge|register)')
PER_MINUTE, PER_ADDRESS_DAY, ADDRESSES = 10, 3, 4096
PER_48_MINUTE, PER_48_DAY = 40, 12


def address_groups(address):
    """(name, per minute, per day) for each group the address counts in. ValueError if it is not an address."""
    parsed = ipaddress.ip_address(address.split('%', 1)[0])
    if parsed.version == 6 and parsed.ipv4_mapped:
        parsed = parsed.ipv4_mapped
    if parsed.version == 4:
        return [(str(parsed), PER_MINUTE, PER_ADDRESS_DAY)]
    return [(str(ipaddress.ip_network((parsed, bits), strict=False)), minute, day)
            for bits, minute, day in ((64, PER_MINUTE, PER_ADDRESS_DAY), (48, PER_48_MINUTE, PER_48_DAY))]


class PublicEnrollment:
    def __init__(self, relay, state, revoked, daily, clock=time.time):
        self.relay, self.state, self.revoked, self.daily, self.clock = relay, Path(state), Path(revoked), daily, clock
        self.salt, self.session_salt = secrets.token_bytes(32), secrets.token_bytes(32)
        self.minutes, self.new_today = {}, {}
        self.day, self.count = self.load()

    def today(self):
        return datetime.datetime.fromtimestamp(self.clock(), datetime.timezone.utc).strftime('%Y-%m-%d')

    def load(self):
        try:
            value = json.loads(self.state.read_text())
            return value['day'], int(value['count'])
        except (OSError, ValueError, KeyError):
            return self.today(), 0

    def save(self):
        temp = str(self.state)+'.new'
        with open(temp, 'w') as f:
            json.dump({'day': self.day, 'count': self.count}, f)
        os.replace(temp, self.state)

    def is_revoked(self, public):
        try:
            return key_id(public) in self.revoked.read_text().split()
        except OSError:
            return False

    def limit(self, address):
        if self.today() != self.day:
            self.day, self.count = self.today(), 0
            self.new_today.clear()
            self.save()
        groups = [(hashlib.sha256(self.salt+name.encode()).digest()[:12], minute, day)
                  for name, minute, day in address_groups(address)]
        now = self.clock()
        rows = []
        for tag, minute, _ in groups:
            times = self.minutes.get(tag)
            if times is None:
                if len(self.minutes) >= ADDRESSES:
                    self.minutes = {k: v for k, v in self.minutes.items() if v and v[-1] > now-60}
                    if len(self.minutes) >= ADDRESSES:
                        raise EnrollmentError(429)
                times = self.minutes[tag] = deque()
            while times and times[0] <= now-60:
                times.popleft()
            if len(times) >= minute:
                raise EnrollmentError(429)
            rows.append(times)
        # Counted only once every group has room, so a refused request spends nothing.
        for times in rows:
            times.append(now)
        return groups

    async def handle(self, action, address, body):
        groups = self.limit(address)
        if action == 'config':
            return self.relay.configuration()
        if not isinstance(body, dict) or not valid_public(body.get('publicKey')) or self.is_revoked(body['publicKey']):
            raise EnrollmentError(403 if isinstance(body, dict) and valid_public(body.get('publicKey')) else 400)
        # Refuse before spending anything once the day's identities are gone.
        if self.count >= self.daily or any(self.new_today.get(tag, 0) >= day for tag, _, day in groups):
            raise EnrollmentError(429)
        session = hashlib.sha256(self.session_salt+body['publicKey'].encode()).hexdigest()
        value = await self.relay.handle(action, session, int((self.clock()+600)*1000), body)
        if action == 'register' and value.get('created') is True:
            self.count += 1
            for tag, _, _ in groups:
                self.new_today[tag] = self.new_today.get(tag, 0)+1
            self.save()
        return value


async def serve(service, reader, writer):
    status, value = 400, {'error': 'request'}
    try:
        head = await asyncio.wait_for(reader.readuntil(b'\r\n\r\n'), 5)
        lines = head.decode('latin-1').split('\r\n')
        method, path, _ = lines[0].split(' ', 2)
        headers = {k.strip().lower(): v.strip() for k, v in (line.split(':', 1) for line in lines[1:] if line)}
        match = ROUTE.fullmatch(path)
        address = headers.get('x-halo-client-ip', '')
        length = headers.get('content-length', '0')
        if method != 'POST' or not match or not address or not re.fullmatch('[0-9]{1,3}', length) or int(length) > 512:
            raise ValueError
        raw = await asyncio.wait_for(reader.readexactly(int(length)), 5)
        body = json.loads(raw) if raw else None
        value = await service.handle(match[1], address, body)
        status = 200
    except EnrollmentError as exc:
        status, value = exc.status, {'error': 'enrollment_refused'}
    except (ValueError, asyncio.TimeoutError, asyncio.IncompleteReadError, asyncio.LimitOverrunError):
        pass
    try:
        data = json.dumps(value).encode()
        writer.write(f'HTTP/1.1 {status} Result\r\nContent-Type: application/json\r\nContent-Length: {len(data)}\r\nConnection: close\r\n\r\n'.encode()+data)
        await writer.drain()
    except OSError:
        pass
    writer.close()


async def main():
    env = os.environ
    token = Path(env['HALO_ENROLLMENT_TOKEN_FILE']).read_text().strip()
    relay = EnrollmentRelay(env.get('HALO_ENROLLMENT_URL', 'http://127.0.0.1:18118'), token, env['HALO_ENROLLMENT_MASTER_KEY'], enrollment_class='public')
    service = PublicEnrollment(relay, env['HALO_PUBLIC_ENROLL_STATE'], env['HALO_PUBLIC_ENROLL_REVOKED'], int(env.get('HALO_PUBLIC_ENROLL_DAILY', '100')))
    listener = await asyncio.start_server(lambda r, w: serve(service, r, w), '127.0.0.1', 18120, limit=4096, backlog=16)
    async with listener:
        await listener.serve_forever()


if __name__ == '__main__':
    asyncio.run(main())
