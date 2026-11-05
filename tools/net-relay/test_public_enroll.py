import asyncio
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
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
                self.run_(s, 'register', 'a', {'publicKey': key(n)})
            self.assertEqual(self.refused(s, 'register', 'a', {'publicKey': key(9)}), 429)
            self.run_(s, 'register', 'b', {'publicKey': key(10)})
            s = self.service(d, daily=4)
            self.assertEqual(self.refused(s, 'register', 'c', {'publicKey': key(11)}), 429)
            self.now += 86400
            self.run_(s, 'register', 'c', {'publicKey': key(11)})

    def test_repeat_key_costs_nothing(self):
        with tempfile.TemporaryDirectory() as d:
            s = self.service(d)
            s.relay.created = False
            self.run_(s, 'register', 'a', {'publicKey': key(1)})
            self.assertEqual(s.count, 0)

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
            self.assertEqual(self.refused(s, 'challenge', 'a', {'publicKey': key(1)}), 403)
            self.run_(s, 'challenge', 'a', {'publicKey': key(2)})

    def test_only_public_routes(self):
        self.assertFalse(P.ROUTE.fullmatch('/v1/dce/enrollment/register'))
        self.assertFalse(P.ROUTE.fullmatch('/v1/public-enrollment/admin'))


if __name__ == '__main__':
    unittest.main()
