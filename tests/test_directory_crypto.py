"""Actual pinned native provider, not Python crypto substitution.

OPENCE_SOURCE points to installed pinned checkout; no download/network needed.
Inherited full-response cases run through the C Monocypher/native SHA provider.
"""
import ctypes as C
import base64
import hashlib
import json
import os
from tests.opence_path import config_value
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from tests import host_cc
from tests.opence_path import pinned_opence
from tests import test_directory_response as response_tests
from tests.test_directory_response import Crypto, VERIFY, U8, P8, Response, Request, Headers, Trust
from tools.net.prepare_directory_crypto import prepare, native_function, CRYPTO_SOURCE, OPENCE_REVISION, MONOCYPHER_ROOT, MONOCYPHER_FILES

ROOT = Path(__file__).resolve().parents[1]

class NativeDirectoryCrypto(response_tests.DirectoryResponse):
    def test_current_client_version_and_wrong_signed_version(self):
        from tools.net.configure_directory import network_version
        from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
        version=network_version()
        key=Ed25519PrivateKey.from_private_bytes(bytes.fromhex(
            'c5aa8df43f9f837bedb7442f31dcb7b166d38535076f094b85ce3a2e0b4458f7'))
        for advertised,accepted in ((version,1),(version-1,0),(version+1,0)):
            raw=bytearray(bytes.fromhex(self.hosts[0]['bytes'])[:-64])
            raw[3:5]=advertised.to_bytes(2,'big')
            entry=self.entry()
            entry['listing']=base64.b64encode(raw+key.sign(b'hceu-lobby-1'+raw)).decode()
            ok,out=self.read(self.envelope([entry]),trust=self.trust(version=version))
            self.assertTrue(ok);self.assertEqual(out.count,accepted)

    @classmethod
    def setUpClass(cls):
        source = pinned_opence()
        if not source: raise unittest.SkipTest('requires OPENCE_SOURCE pinned checkout')
        super().setUpClass()
        try:
            cls.prepared = prepare(Path(source), Path(cls.tmp.name) / 'native')
        except SystemExit as stop:   # tools/net require_pin: its own git call can miss a pin that pinned_opence found (safe.directory form); a SystemExit skips the class cleanups, so response.so stayed loaded and the temp dir delete failed at exit on Windows
            raise unittest.SkipTest(str(stop))
        cc = shutil.which(os.environ.get('CC', 'cc'))
        lib = Path(cls.tmp.name) / 'native-provider.so'
        cls.provider_sources = cls.sources + [str(ROOT / 'src/net/directory_crypto.c')] + [
            str(cls.prepared / name) for name in ('directory_native_crypto.c', 'monocypher.c', 'monocypher-ed25519.c')]
        subprocess.run([cc, '-std=c11', '-Os', '-Wall', '-Wextra', '-Werror', '-shared', '-fPIC',
                        '-I', str(cls.prepared), *cls.provider_sources, '-o', str(lib)], check=True, timeout=60)
        cls.lib = C.CDLL(str(lib))
        cls.addClassCleanup(host_cc.unload_library, cls.lib)
        cls.lib.directory_crypto_native.argtypes = [C.POINTER(Crypto)]
        cls.native = Crypto()
        cls.lib.directory_crypto_native(C.byref(cls.native))
        cls.lib.directory_response_read.argtypes = [C.POINTER(Response), P8, C.c_size_t,
                                                  C.POINTER(Headers), C.POINTER(Trust), C.POINTER(Crypto)]
        cls.lib.directory_request_begin.argtypes = [C.POINTER(Request), C.c_uint32, C.c_int]
        cls.lib.directory_request_begin.restype = C.c_uint32
        cls.lib.directory_request_append.argtypes = [C.POINTER(Request), C.c_uint32, C.c_void_p, C.c_size_t]
        cls.lib.directory_request_finish.argtypes = [C.POINTER(Request), C.c_uint32, C.POINTER(Headers),
                                                   C.POINTER(Trust), C.POINTER(Crypto)]
        cls.lib.directory_request_cancel.argtypes = [C.POINTER(Request)]
        cls.lib.directory_request_tick.argtypes = [C.POINTER(Request), C.c_uint32]
        cls.lib.p2p_ed25519_verify.argtypes = [P8, P8, C.c_int, P8]
        cls.lib.crypto_ed25519_check.argtypes = [P8, P8, P8, C.c_size_t]
        def observed(ctx, key, message, n, signature):
            cls.messages.append((C.string_at(key, 32), C.string_at(message, n)))
            return cls.native.verify(ctx, key, message, n, signature)
        cls.verify_cb = VERIFY(observed)
        cls.sha_cb = cls.native.sha256
        cls.crypto = Crypto(cls.verify_cb, cls.sha_cb, None)

    @staticmethod
    def buf(data): return (U8 * len(data)).from_buffer_copy(data)

    def native_verify(self, key, message, signature):
        return self.native.verify(None, self.buf(key), self.buf(message), len(message), self.buf(signature))

    def test_exact_native_source_and_license_provenance(self):
        upstream = (self.prepared / 'pinned_source' / CRYPTO_SOURCE).read_text()
        generated = (self.prepared / 'directory_native_crypto.c').read_text()
        for name in ('p2p_equal', 'p2p_ed25519_to_x25519', 'p2p_ed25519_verify'):
            self.assertIn(native_function(upstream, name), generated)
        self.assertIn(upstream[upstream.index('struct sha256\n'):upstream.index('void p2p_hmac_sha256(')].rstrip(), generated)
        manifest = json.loads((self.prepared / 'provenance.json').read_text())
        self.assertEqual(manifest['opence_revision'], OPENCE_REVISION)
        for name, digest in manifest['source_sha256'].items():
            self.assertEqual(hashlib.sha256((self.prepared / 'pinned_source' / name).read_bytes()).hexdigest(), digest)
        for name in manifest['licenses']:
            self.assertGreater(len((self.prepared / name).read_bytes()), 100)
        for name in MONOCYPHER_FILES:
            self.assertEqual((self.prepared / name).read_bytes(),
                             (self.prepared / 'pinned_source' / MONOCYPHER_ROOT / name).read_bytes())

    def test_preparation_refuses_collision_and_preserves_foreign_files(self):
        output = Path(self.tmp.name) / 'foreign-output'
        output.mkdir()
        foreign = output / 'monocypher.c'
        original = b'owner-owned artifact; preserve exact bytes\x00\xff'
        foreign.write_bytes(original)
        with self.assertRaises(FileExistsError):
            prepare(Path(pinned_opence()), output)
        self.assertEqual(foreign.read_bytes(), original)
        self.assertEqual([p.name for p in output.iterdir()], ['monocypher.c'])
        manifest = (self.prepared / 'provenance.json').read_bytes()
        with self.assertRaises(FileExistsError):
            prepare(Path(pinned_opence()), self.prepared)
        self.assertEqual((self.prepared / 'provenance.json').read_bytes(), manifest)

    def test_sha256_standard_padding_and_maximum_body(self):
        for n in (0, 1, 3, 55, 56, 63, 64, 65, 127, 128, 1024, 16384):
            data = bytes((i * 17 + 3) & 255 for i in range(n))
            out = (U8 * 32)()
            self.assertEqual(self.native.sha256(None, self.buf(data), n, out), 1)
            self.assertEqual(bytes(out), hashlib.sha256(data).digest())
        out = (U8 * 32)()
        self.assertEqual(self.native.sha256(None, None, 0, out), 1)
        self.assertEqual(bytes(out), hashlib.sha256(b'').digest())
        for pointer, n in ((None, 1), (self.buf(b'x'), 16385)):
            C.memset(out, 0xa5, 32)
            self.assertEqual(self.native.sha256(None, pointer, n, out), 0)
            self.assertEqual(bytes(out), bytes(32))

    def test_rfc8032_empty_message_and_malformed_signatures(self):
        key = bytes.fromhex('d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a')
        sig = bytes.fromhex('e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e06522490155'
                            '5fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b')
        self.assertEqual(self.native_verify(key, b'', sig), 1)
        for i in range(64):
            bad = bytearray(sig); bad[i] ^= 1
            self.assertEqual(self.native_verify(key, b'', bad), 0)
            self.assertEqual(self.lib.p2p_ed25519_verify(self.buf(key), self.buf(b''), 0, self.buf(bad)), 0)
        order = (1 << 252) + 27742317777372353535851937790883648493
        for scalar in (order, order + 1, (1 << 256) - 1):
            self.assertEqual(self.native_verify(key, b'', sig[:32] + scalar.to_bytes(32, 'little')), 0)
        self.assertEqual(self.native_verify(key, b'changed', sig), 0)
        self.assertEqual(self.native_verify(key, b'', b'\xff' * 32 + sig[32:]), 0)

    def test_native_small_order_key_gate_not_bare_equation_only(self):
        identity = bytes([1]) + bytes(31)
        forged = identity + bytes(32)
        message = b'arbitrary attacker chosen listing'
        # Bare equation accepts trivial identity forgery; native mandatory
        # small-order gate must reject it before any output becomes trusted.
        self.assertEqual(self.lib.crypto_ed25519_check(self.buf(forged), self.buf(identity),
                         self.buf(message), len(message)), 0)
        p = (1 << 255) - 19
        for y in (0, 1, p - 1, p, p + 1):
            for sign in (0, 1):
                key = (y | (sign << 255)).to_bytes(32, 'little')
                self.assertEqual(self.native_verify(key, message, forged), 0)
                self.assertEqual(self.lib.p2p_ed25519_verify(self.buf(key), self.buf(message),
                                 len(message), self.buf(forged)), 0)

    def test_provider_bounds_and_missing_pointers(self):
        key, sig, msg = self.buf(bytes(32)), self.buf(bytes(64)), self.buf(b'x')
        self.assertEqual(self.native.verify(None, None, msg, 1, sig), 0)
        self.assertEqual(self.native.verify(None, key, msg, 1, None), 0)
        self.assertEqual(self.native.verify(None, key, None, 1, sig), 0)
        self.assertEqual(self.native.verify(None, key, msg, 16385, sig), 0)
        self.assertEqual(self.native.sha256(None, msg, 1, None), 0)
        self.lib.directory_crypto_native(None)

    def test_native_provider_sanitizer_vectors(self):
        cc = shutil.which(os.environ.get('CC', 'cc'))
        host_cc.skip_unless_sanitizer(self, ['-fsanitize=address,undefined'], cc)
        with tempfile.TemporaryDirectory(prefix='native-crypto-bounds-') as tmp:
            exe = Path(tmp) / 'crypto'
            subprocess.run([host_cc.cc_for(['-fsanitize=address,undefined'], cc), '-std=c11', '-Os', '-Wall', '-Wextra', '-Werror',
                            '-fsanitize=address,undefined', '-I', str(ROOT / 'src'), '-I', str(self.prepared),
                            str(ROOT / 'tests/directory_crypto_probe.c'), *self.provider_sources,
                            '-o', str(exe)], check=True, timeout=60)
            run = subprocess.run([str(exe)], text=True, capture_output=True, timeout=30)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)

if __name__ == '__main__': unittest.main()
