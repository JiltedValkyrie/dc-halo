"""Host checks, including the browser's own VMU reader as the reference. No network, no Flycast."""
import base64
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

import tester as T
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
from cryptography.hazmat.primitives.serialization import Encoding, PublicFormat

HERE = Path(__file__).resolve().parent


class Reply:
    def __init__(self, body, headers):
        self.body, self.headers = body, headers

    def read(self, n):
        return self.body[:n]

    def __enter__(self):
        return self

    def __exit__(self, *a):
        return False


class Kit(unittest.TestCase):
    def test_seed_fresh_identity_and_saves_kept(self):
        with tempfile.TemporaryDirectory() as d:
            path = Path(d)/'v.bin'
            first, created = T.prepare_vmu(path, 1793800000)
            self.assertTrue(created)
            data = bytearray(path.read_bytes())
            T.put_file(data, 'SAVE', b'game')
            path.write_bytes(data)
            seed1 = T.get_file(data, 'HALONETR')[136:168]
            again, created = T.prepare_vmu(path, 1793800100)
            data = path.read_bytes()
            self.assertFalse(created)
            self.assertEqual(first, again)
            self.assertNotEqual(seed1, T.get_file(data, 'HALONETR')[136:168])
            self.assertEqual(T.get_file(data, 'SAVE')[:4], b'game')

    @unittest.skipUnless(shutil.which('node') and (HERE/'../browser-test/public/vmu.mjs').exists(), 'node and the browser test tool required')
    def test_browser_reader_accepts_vmu(self):
        with tempfile.TemporaryDirectory() as d:
            path = Path(d)/'v.bin'
            T.prepare_vmu(path, 1793800000)
            module = (HERE/'../browser-test/public/vmu.mjs').resolve().as_uri()
            script = f"""import {{parseVmu,validateOwnedFile}} from {json.dumps(module)};import fs from 'fs';
const b=new Uint8Array(fs.readFileSync(process.argv[1]));parseVmu(b);
if(!await validateOwnedFile(b,'HALONETK')||!await validateOwnedFile(b,'HALONETR'))process.exit(3);console.log('ok')"""
            out = subprocess.run(['node', '--input-type=module', '-e', script, str(path)], capture_output=True, text=True)
            self.assertEqual(out.stdout.strip(), 'ok', out.stderr)

    def signed(self, key, utc, stamp=None, tamper=False):
        body = json.dumps({'master': {'time': utc}}).encode()
        signature = base64.b64encode(key.sign(body)).decode()
        return lambda url, timeout: Reply(body+(b' ' if tamper else b''), {'Signature': 'ed25519='+signature, 'Signature-Time': str(stamp or utc)})

    def test_signed_time(self):
        key = Ed25519PrivateKey.generate()
        pin = key.public_key().public_bytes(Encoding.Raw, PublicFormat.Raw).hex()
        self.assertEqual(T.signed_time('https://x', pin, self.signed(key, 1793800000)), 1793800000)
        for opener in (self.signed(key, 1793800000, tamper=True), self.signed(Ed25519PrivateKey.generate(), 1793800000), self.signed(key, 1793800000, stamp=5)):
            with self.assertRaises(T.KitError):
                T.signed_time('https://x', pin, opener)

    def test_clock_window(self):
        T.check_clock(1000, 1300)
        with self.assertRaises(T.KitError):
            T.check_clock(1000, 1301)

    def test_owner_choices_required(self):
        with self.assertRaises(T.KitError):
            T.enroll({}, bytes(32))
        with tempfile.TemporaryDirectory() as d:
            with self.assertRaises(T.KitError):
                T.fetch_image({}, Path(d))
            image = Path(d)/'i'
            image.write_bytes(b'x')
            with self.assertRaises(T.KitError):
                T.fetch_image({'source': 'local', 'path': str(image), 'sha256': '0'*64}, Path(d))


if __name__ == '__main__':
    unittest.main()
