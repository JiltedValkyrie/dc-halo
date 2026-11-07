import asyncio
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time
import unittest

here = Path(__file__).resolve().parent
sys.path[:0] = [str(here), str(here/'../browser-test/gateway')]
import public_enroll as P
import revoke_key
from enrollment import EnrollmentError, key_id


class Relay:
    created = True

    def configuration(self):
        return {'protocol': 1}

    async def handle(self, action, session, expiry, body):
        return {'created': self.created} if action == 'register' else {'challenge': 'x'}


def key(n):
    return 'ed25519:'+f'{n:064x}'


class Public(unittest.TestCase):
    def service(self, d, daily=100):
        self.now = 1793800000.0
        return P.PublicEnrollment(Relay(), Path(d)/'s.json', Path(d)/'revoked.txt', daily, lambda: self.now)

    def run_(self, s, action, address, body=None):
        return asyncio.run(s.handle(action, address, body))

    def refused(self, s, *args):
        with self.assertRaises(EnrollmentError) as c:
            self.run_(s, *args)
        return c.exception.status

    def test_ipv6_counts_by_64_and_48(self):
        with tempfile.TemporaryDirectory() as d:
            s = self.service(d, daily=1000)
            for n in range(P.PER_ADDRESS_DAY):
                self.run_(s, 'register', f'2001:db8:1:1::{n+1:x}', {'publicKey': key(n)})
            # Same /64, another host part.
            self.assertEqual(self.refused(s, 'register', '2001:db8:1:1:ffff::9', {'publicKey': key(50)}), 429)
            # Other /64s of one /48 run out together.
            n = 100
            for subnet in range(2, 2+(P.PER_48_DAY-P.PER_ADDRESS_DAY)):
                self.run_(s, 'register', f'2001:db8:1:{subnet:x}::1', {'publicKey': key(n)})
                n += 1
            self.assertEqual(self.refused(s, 'register', '2001:db8:1:ff::1', {'publicKey': key(n)}), 429)
            self.run_(s, 'register', '2001:db8:2:1::1', {'publicKey': key(n)})

    def test_ipv6_minute_limit_uses_the_64(self):
        with tempfile.TemporaryDirectory() as d:
            s = self.service(d)
            for n in range(P.PER_MINUTE):
                self.run_(s, 'config', f'2001:db8:1:1::{n+1:x}')
            self.assertEqual(self.refused(s, 'config', '2001:db8:1:1::ffff'), 429)
            self.run_(s, 'config', '2001:db8:1:2::1')

    def test_mapped_ipv4_is_the_same_client_and_junk_is_refused(self):
        self.assertEqual(P.address_groups('::ffff:198.51.100.1')[0][0], '198.51.100.1')
        self.assertEqual(len(P.address_groups('198.51.100.1')), 1)
        self.assertEqual(P.address_groups('fe80::1%eth0')[0][0], 'fe80::/64')
        with self.assertRaises(ValueError):
            P.address_groups('not an address')

    def test_per_address_minute(self):
        with tempfile.TemporaryDirectory() as d:
            s = self.service(d)
            for _ in range(P.PER_MINUTE):
                self.run_(s, 'config', '198.51.100.1')
            self.assertEqual(self.refused(s, 'config', '198.51.100.1'), 429)
            self.run_(s, 'config', '198.51.100.2')
            self.now += 61
            self.run_(s, 'config', '198.51.100.1')

    def test_identities_per_address_and_day_survive_restart(self):
        with tempfile.TemporaryDirectory() as d:
            s = self.service(d, daily=4)
            for n in range(P.PER_ADDRESS_DAY):
                self.run_(s, 'register', '198.51.100.1', {'publicKey': key(n)})
            self.assertEqual(self.refused(s, 'register', '198.51.100.1', {'publicKey': key(9)}), 429)
            self.run_(s, 'register', '198.51.100.2', {'publicKey': key(10)})
            s = self.service(d, daily=4)
            self.assertEqual(self.refused(s, 'register', '198.51.100.3', {'publicKey': key(11)}), 429)
            self.now += 86400
            self.run_(s, 'register', '198.51.100.3', {'publicKey': key(11)})

    def test_repeat_key_costs_nothing(self):
        with tempfile.TemporaryDirectory() as d:
            s = self.service(d)
            s.relay.created = False
            self.run_(s, 'register', '198.51.100.1', {'publicKey': key(1)})
            self.assertEqual(s.policy.locked_count(), 0)

    def test_no_address_on_disk(self):
        with tempfile.TemporaryDirectory() as d:
            s = self.service(d)
            self.run_(s, 'register', '198.51.100.7', {'publicKey': key(1)})
            self.assertNotIn('198.51', (Path(d)/'s.json').read_text())
            self.assertEqual(set(json.loads((Path(d)/'s.json').read_text())), {'day', 'count'})

    def test_revoke_removes_and_blocks_return(self):
        with tempfile.TemporaryDirectory() as d:
            (Path(d)/'approved.json').write_text(json.dumps([{'public_key': key(1)}, {'public_key': key(2)}]))
            self.assertEqual(revoke_key.revoke(key_id(key(1)), d), 1)
            self.assertEqual(json.loads((Path(d)/'approved.json').read_text()), [{'public_key': key(2)}])
            s = self.service(d)
            self.assertEqual(self.refused(s, 'challenge', '198.51.100.1', {'publicKey': key(1)}), 403)
            self.run_(s, 'challenge', '198.51.100.1', {'publicKey': key(2)})

    def test_made_up_keys_share_one_session(self):
        seen = set()

        class Sessions(Relay):
            async def handle(self, action, session, expiry, body):
                seen.add(session)
                return {'challenge': 'x'}
        with tempfile.TemporaryDirectory() as d:
            s = P.PublicEnrollment(Sessions(), Path(d)/'s.json', Path(d)/'revoked.txt', 100, time.time)
            for n in range(5):
                self.run_(s, 'challenge', '198.51.100.1', {'publicKey': key(n)})
            self.assertEqual(len(seen), 1)
            for n in range(3):
                self.run_(s, 'challenge', f'2001:db8:1:{n+1:x}::1', {'publicKey': key(n)})
            self.assertEqual(len(seen), 2)   # one /48

    def test_table_sizes_are_set_by_the_service(self):
        relay = P.EnrollmentRelay('http://127.0.0.1:1', 'a'*64, key(1), enrollment_class='public', sessions=P.RELAY_SESSIONS, pending=P.RELAY_PENDING)
        now = 1000.0
        for n in range(64):
            relay.rate(f'{n:064x}', 'config', now)
        self.assertEqual(len(relay.rates), 64)
        relay.rate(f'{99:064x}', 'config', now)   # the old limit was 64

    def test_only_public_routes(self):
        self.assertFalse(P.ROUTE.fullmatch('/v1/dce/enrollment/register'))
        self.assertFalse(P.ROUTE.fullmatch('/v1/public-enrollment/admin'))


if __name__ == '__main__':
    unittest.main()
