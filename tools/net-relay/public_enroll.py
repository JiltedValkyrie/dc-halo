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
from enrollment import EnrollmentError, EnrollmentRelay
from enrollment_policy import EnrollmentPolicy

ROUTE = re.compile(r'/v1/public-enrollment/(config|challenge|register)')
PER_MINUTE, PER_ADDRESS_DAY, ADDRESSES = 10, 3, 4096
PER_48_MINUTE, PER_48_DAY = 40, 12
RELAY_SESSIONS, RELAY_PENDING = 1024, 256   # rows are small; one per client group here, one per browser session on the gateway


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
        self.relay, self.clock = relay, clock
        self.policy = EnrollmentPolicy(state, revoked, daily, clock)
        self.session_salt = secrets.token_bytes(32)
        self.minutes = {}

    def limit(self, address):
        groups = [(self.policy.group_tag(name), minute, day)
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
        caps = [(tag, day) for tag, _, day in groups]
        if not isinstance(body, dict):
            raise EnrollmentError(400)
        # Refuse before spending anything once the day's identities are gone.
        self.policy.check(body.get('publicKey'), caps)
        # One table row per client group, not per key: a stranger's made-up keys cannot fill the tables (S3-26). The widest group
        # is last, so one IPv6 /48 holds one row. A second device in that group retries if its challenge is replaced.
        session = hashlib.sha256(self.session_salt+groups[-1][0]).hexdigest()
        value = await self.relay.handle(action, session, int((self.clock()+600)*1000), body)
        if action == 'register':
            self.policy.record(value, caps)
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
    relay = EnrollmentRelay(env.get('HALO_ENROLLMENT_URL', 'http://127.0.0.1:18118'), token, env['HALO_ENROLLMENT_MASTER_KEY'], enrollment_class='public', sessions=RELAY_SESSIONS, pending=RELAY_PENDING)
    service = PublicEnrollment(relay, env['HALO_PUBLIC_ENROLL_STATE'], env['HALO_PUBLIC_ENROLL_REVOKED'], int(env.get('HALO_PUBLIC_ENROLL_DAILY', '100')))
    listener = await asyncio.start_server(lambda r, w: serve(service, r, w), '127.0.0.1', 18120, limit=4096, backlog=16)
    async with listener:
        await listener.serve_forever()


if __name__ == '__main__':
    asyncio.run(main())
