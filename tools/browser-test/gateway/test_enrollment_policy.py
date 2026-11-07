"""S2-8: the browser route obeys the same refused list, caps and day total as public sign-up."""
import asyncio
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest

import enrollment_policy as E
from enrollment import EnrollmentError, key_id

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../net-relay'))
import public_enroll as P  # noqa: E402

A, B = '1'*32, '2'*32


def key(n):
    return 'ed25519:'+f'{n:064x}'


class Relay:
    created = True
    calls = 0

    def configuration(self):
        return {'protocol': 1}

    async def handle(self, action, session, expiry, body, client=None):
        self.calls += 1
        return {'created': self.created} if action == 'register' else {'protocol': 1}


class Browser(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.d = Path(tmp.name)
        self.now = 1793800000.0
        self.relay = Relay()

    def route(self, daily=100):
        return E.GuardedEnrollment(self.relay, E.EnrollmentPolicy(self.d/'s.json', self.d/'revoked.txt', daily, lambda: self.now))

    def call(self, g, action, n=0, client=A):
        body = None if action == 'config' else {'publicKey': key(n)}
        return asyncio.run(g.handle(action, 's'*64, 0, body, client=client))

    def refused(self, *args, **kw):
        with self.assertRaises(EnrollmentError) as c:
            self.call(*args, **kw)
        return c.exception.status

    def test_master_key_reaches_the_gateway_start_check(self):
        relay = Relay()
        relay.master_public = key(9)
        guarded = E.GuardedEnrollment(relay, None)
        self.assertEqual(guarded.master_public, relay.master_public)

    def test_revoked_key_cannot_return(self):
        g = self.route()
        (self.d/'revoked.txt').write_text(key_id(key(1))+'\n')
        self.assertEqual(self.refused(g, 'challenge', 1), 403)
        self.assertEqual(self.refused(g, 'register', 1), 403)
        self.assertEqual(self.relay.calls, 0)
        self.call(g, 'challenge', 2)

    def test_unreadable_list_fails_closed(self):
        g = self.route()
        (self.d/'revoked.txt').mkdir()
        self.assertEqual(self.refused(g, 'challenge', 1), 503)

    def test_cap_per_client(self):
        g = self.route()
        for n in range(E.PER_CLIENT_DAY):
            self.call(g, 'register', n)
        self.assertEqual(self.refused(g, 'challenge', 50), 429)
        self.call(g, 'register', 51, client=B)
        self.now += 86400
        self.call(g, 'register', 52)

    def test_repeat_key_costs_nothing(self):
        g = self.route()
        self.relay.created = False
        for _ in range(E.PER_CLIENT_DAY+2):
            self.call(g, 'register', 1)
        self.assertEqual(g.policy.locked_count(), 0)

    def test_no_client_tag_is_refused_but_config_works(self):
        g = self.route()
        self.assertEqual(self.refused(g, 'challenge', 1, client=None), 403)
        self.call(g, 'config', client=None)

    def test_bad_body_is_refused(self):
        g = self.route()
        with self.assertRaises(EnrollmentError) as c:
            asyncio.run(g.handle('challenge', 's'*64, 0, ['x'], client=A))
        self.assertEqual(c.exception.status, 400)

    def test_day_total_is_shared_with_public_enroll(self):
        console = P.PublicEnrollment(self.relay, self.d/'s.json', self.d/'revoked.txt', 2, lambda: self.now)
        browser = self.route(daily=2)
        asyncio.run(console.handle('register', '198.51.100.1', {'publicKey': key(1)}))
        self.call(browser, 'register', 2)
        self.assertEqual(json.loads((self.d/'s.json').read_text())['count'], 2)
        self.assertEqual(self.refused(browser, 'register', 3, client=B), 429)
        with self.assertRaises(EnrollmentError):
            asyncio.run(console.handle('register', '198.51.100.2', {'publicKey': key(4)}))


if __name__ == '__main__':
    unittest.main()
