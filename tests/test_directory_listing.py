"""C parser against upstream public vectors and real host Ed25519 provider.

Test callback is NOT the Dreamcast provider. Master JSON/TLS remain unimplemented.
"""
import base64
import ctypes as C
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from tests import host_cc

ROOT = Path(__file__).resolve().parents[1]
U8 = C.c_uint8
P8 = C.POINTER(U8)
VERIFY = C.CFUNCTYPE(C.c_int, C.c_void_p, P8, P8, C.c_size_t, P8)

class Listing(C.Structure):
    _fields_ = [("sequence", C.c_uint32), ("time", C.c_uint32),
                ("network_version", C.c_uint16)] + [
                    (n, U8) for n in ("flags", "players", "capacity", "engine", "kind")] + [
                ("key", U8 * 32), ("token", U8 * 16), ("sealed_token", U8 * 56),
                ("name", C.c_char * 33), ("map", C.c_char * 33), ("gametype", C.c_char * 25)]

class DirectoryListing(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cc = shutil.which(os.environ.get("CC", "cc"))
        if not cc:
            raise unittest.SkipTest("requires host C compiler")
        try:
            from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PublicKey
        except ImportError:
            raise unittest.SkipTest("requires host cryptography test provider")
        cls.tmp = tempfile.TemporaryDirectory(prefix="dce-listing-")
        cls.addClassCleanup(cls.tmp.cleanup)
        so = Path(cls.tmp.name) / "listing.so"
        subprocess.run([cc, "-std=c11", "-Os", "-Wall", "-Wextra", "-Werror",
                        "-shared", "-fPIC", str(ROOT / "src/net/directory_listing.c"),
                        "-o", str(so)], check=True, timeout=60)
        cls.lib = C.CDLL(str(so))
        cls.addClassCleanup(host_cc.unload_library, cls.lib)   # Windows: a loaded DLL cannot be deleted with its temp dir
        cls.lib.directory_listing_read.argtypes = [C.POINTER(Listing), P8, C.c_size_t,
                                                  C.c_uint16, VERIFY, C.c_void_p]
        cls.lib.directory_listing_read.restype = C.c_int
        cls.vectors = json.loads((ROOT / "tests/directory_listing_vectors.json").read_text())["listings"]
        cls.calls = []
        def verify(context, key, message, length, signature):
            del context
            key, message, signature = C.string_at(key, 32), C.string_at(message, length), C.string_at(signature, 64)
            cls.calls.append(message)
            try:
                Ed25519PublicKey.from_public_bytes(key).verify(signature, message)
                return 1
            except Exception:
                return 0
        cls.verify = VERIFY(verify)

    def parse(self, raw, version=38, provider=True):
        data = (U8 * len(raw)).from_buffer_copy(raw)
        result = Listing()
        C.memset(C.byref(result), 0xa5, C.sizeof(result))
        ok = self.lib.directory_listing_read(C.byref(result), data, len(raw), version,
                                             self.verify if provider else VERIFY(), None)
        if not ok:
            self.assertEqual(bytes(result), bytes(C.sizeof(result)))
        return ok, result

    def test_fixed_upstream_vectors(self):
        for item in self.vectors:
            with self.subTest(item=item['description']):
                raw = bytes.fromhex(item['bytes'])
                ok, got = self.parse(raw)
                expected = item['valid'] and not (item['flags'] & 8)
                self.assertEqual(bool(ok), expected)
                if ok:
                    for name in ('flags', 'sequence', 'time', 'players', 'engine', 'kind', 'network_version'):
                        self.assertEqual(getattr(got, name), item[name])
                    self.assertEqual(got.capacity, item['max_players'])
                    for name in ('name', 'map', 'gametype'):
                        self.assertEqual(getattr(got, name).decode(), item[name])
                    self.assertEqual(self.calls[-1].hex(), item['signed_message'])
                    self.assertTrue(self.calls[-1].startswith(b'hceu-lobby-1HL'))
                    if item['flags'] & 16:
                        self.assertEqual(bytes(got.token), bytes(16))
                        self.assertEqual(bytes(got.sealed_token), raw[46:102])
                    else:
                        self.assertEqual(bytes(got.token), raw[46:62])
                        self.assertEqual(bytes(got.sealed_token), bytes(56))

    def test_missing_provider_and_wrong_version(self):
        raw = bytes.fromhex(self.vectors[0]['bytes'])
        self.assertFalse(self.parse(raw, provider=False)[0])
        self.assertFalse(self.parse(raw, version=40)[0])
        self.assertFalse(self.parse(raw, version=0)[0])

    def test_every_byte_mutation_and_truncation(self):
        raw = bytes.fromhex(self.vectors[0]['bytes'])
        for i in range(len(raw)):
            with self.subTest(byte=i):
                changed = bytearray(raw)
                changed[i] ^= 1
                self.assertFalse(self.parse(changed)[0])
                self.assertFalse(self.parse(raw[:i])[0])
        self.assertFalse(self.parse(raw + b'\0')[0])
        self.assertFalse(self.parse(bytes(269))[0])

    def test_verified_nonprintable_and_maximum_names(self):
        from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
        from cryptography.hazmat.primitives.serialization import Encoding, PublicFormat
        # RFC8032 test seed, never an operator or deployed master key.
        key = Ed25519PrivateKey.from_private_bytes(bytes.fromhex('9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60'))
        raw = bytearray(bytes.fromhex(self.vectors[0]['bytes'])[:65])
        raw[14:46] = key.public_key().public_bytes(Encoding.Raw, PublicFormat.Raw)
        for name in (b'A\x01B\0ignored' + b'x' * 20, b'm' * 32, b'g' * 24):
            raw.extend(bytes([len(name)]) + name)
        raw.extend(bytes(8))
        signed = bytes(raw) + key.sign(b'hceu-lobby-1' + raw)
        ok, got = self.parse(signed)
        self.assertTrue(ok)
        self.assertEqual(got.name, b'A?B')
        self.assertEqual(got.map, b'm' * 32)
        self.assertEqual(got.gametype, b'g' * 24)
        raw[63] = 0
        self.assertFalse(self.parse(bytes(raw) + key.sign(b'hceu-lobby-1' + raw))[0])

    def test_directory_embedded_listing_boundary(self):
        # /v1/servers -> servers[].listing -> decodeListing, matching sibling
        # client.mjs and upstream servers.js. Synthetic envelope, not a claim
        # that this C module verifies JSON/master signature or entry expiry.
        original = bytes.fromhex(self.vectors[0]['bytes'])
        body = json.dumps({'protocol': 1, 'servers': [{
            'listing': base64.b64encode(original).decode(),
            'name': 'untrusted display override', 'players': 99}]})
        entry = json.loads(body)['servers'][0]
        ok, got = self.parse(base64.b64decode(entry['listing'], validate=True))
        self.assertTrue(ok)
        self.assertEqual(got.name, b'OpenCE Dedicated')
        self.assertEqual(got.players, 5)

    def test_sanitizer_bounds(self):
        cc = shutil.which(os.environ.get('CC', 'cc'))
        host_cc.skip_unless_sanitizer(self, ['-fsanitize=address,undefined'], cc)
        with tempfile.TemporaryDirectory(prefix='listing-bounds-') as tmp:
            tmp = Path(tmp)
            fixture = tmp / 'listing.bin'
            fixture.write_bytes(bytes.fromhex(self.vectors[0]['bytes']))
            exe = tmp / 'bounds'
            subprocess.run([host_cc.cc_for(['-fsanitize'], cc), '-std=c11', '-Os', '-Wall', '-Wextra', '-Werror',
                            '-fsanitize=address,undefined', '-I', str(ROOT / 'src'),
                            str(ROOT / 'tests/directory_listing_bounds_test.c'),
                            str(ROOT / 'src/net/directory_listing.c'), '-o', str(exe)],
                           check=True, timeout=60)
            result = subprocess.run([str(exe), str(fixture)], text=True, capture_output=True, timeout=20)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn('listing bounds passed', result.stdout)

if __name__ == '__main__':
    unittest.main()
