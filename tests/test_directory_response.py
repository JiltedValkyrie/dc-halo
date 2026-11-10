"""Authenticated master JSON -> typed entries -> request lifecycle.

Host crypto callback exercises actual signatures, not runtime TLS/entropy.
Optional pinned OpenCE JS oracle requires DIRECTORY_REFERENCE_VERIFIER + NODE.
"""
import base64
import ctypes as C
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from tests.test_directory_listing import Listing, VERIFY, P8, U8
from tests import host_cc

ROOT = Path(__file__).resolve().parents[1]
SHA256 = C.CFUNCTYPE(C.c_int, C.c_void_p, P8, C.c_size_t, P8)
class Text(C.Structure):
    _fields_ = [('data', C.c_char_p), ('size', C.c_size_t)]
class Headers(C.Structure):
    _fields_ = [('signature', Text), ('signature_key', Text)]
class Crypto(C.Structure):
    _fields_ = [('verify', VERIFY), ('sha256', SHA256), ('context', C.c_void_p)]
class Trust(C.Structure):
    _fields_ = [('key', U8 * 32), ('now', C.c_uint32), ('network_version', C.c_uint16), ('time_trusted', U8), ('nonce', C.c_char_p)]
class Entry(C.Structure):
    _fields_ = [('listing', Listing), ('updated', C.c_uint32), ('id', C.c_char * 17), ('reachable', U8)]
class Response(C.Structure):
    _fields_ = [('entries', Entry * 16), ('master_time', C.c_uint32), ('count', C.c_uint)]
class Request(C.Structure):
    _fields_ = [('response', U8 * 16384), ('result', Response), ('generation', C.c_uint32),
                ('started_ms', C.c_uint32), ('length', C.c_size_t), ('status', C.c_int)]

class DirectoryResponse(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cc = shutil.which(os.environ.get('CC', 'cc'))
        if not cc: raise unittest.SkipTest('requires host C compiler')
        try:
            from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PublicKey, Ed25519PrivateKey
        except ImportError:
            raise unittest.SkipTest('requires host cryptography test provider')
        cls.tmp = tempfile.TemporaryDirectory(prefix='directory-response-')
        cls.addClassCleanup(cls.tmp.cleanup)
        lib = Path(cls.tmp.name) / 'response.so'
        cls.sources = [str(ROOT / 'src/net' / ('directory_' + name + '.c')) for name in ('request', 'response', 'listing')]
        subprocess.run([cc, '-std=c11', '-Os', '-Wall', '-Wextra', '-Werror', '-shared', '-fPIC',
                        *cls.sources, '-o', str(lib)], check=True, timeout=60)
        cls.lib = C.CDLL(str(lib))
        cls.addClassCleanup(host_cc.unload_library, cls.lib)   # Windows: a loaded DLL cannot be deleted with its temp dir
        cls.lib.directory_response_read.argtypes = [C.POINTER(Response), P8, C.c_size_t,
                                                   C.POINTER(Headers), C.POINTER(Trust), C.POINTER(Crypto)]
        cls.lib.directory_request_begin.argtypes = [C.POINTER(Request), C.c_uint32, C.c_int]
        cls.lib.directory_request_begin.restype = C.c_uint32
        cls.lib.directory_request_append.argtypes = [C.POINTER(Request), C.c_uint32, C.c_void_p, C.c_size_t]
        cls.lib.directory_request_finish.argtypes = [C.POINTER(Request), C.c_uint32, C.POINTER(Headers),
                                                    C.POINTER(Trust), C.POINTER(Crypto)]
        cls.lib.directory_request_cancel.argtypes = [C.POINTER(Request)]
        cls.lib.directory_request_tick.argtypes = [C.POINTER(Request), C.c_uint32]
        cls.fixture = json.loads((ROOT / 'tests/directory_response_vectors.json').read_text())
        cls.hosts = json.loads((ROOT / 'tests/directory_listing_vectors.json').read_text())['listings']
        cls.master_public = bytes.fromhex(cls.fixture['master_public_key'][8:])
        # Published RFC8032 vector seed, not an operator/deployed identity.
        cls.master_private = Ed25519PrivateKey.from_private_bytes(bytes.fromhex(
            '4ccd089b28ff96da9db6c346ec114e0f5b8a319f35aba624da8cf6ed4fb8a6fb'))
        cls.messages = []
        def verify(ctx, key, message, n, signature):
            del ctx
            key, message, signature = C.string_at(key, 32), C.string_at(message, n), C.string_at(signature, 64)
            cls.messages.append((key, message))
            # Match OpenCE small-order conversion check before Ed25519 verify.
            y = int.from_bytes(key, 'little') & ((1 << 255) - 1)
            p = (1 << 255) - 19
            if y >= p or y == 1: return 0
            u = (1 + y) * pow(1 - y, -1, p) % p
            if u in (0, 1, p - 1,
                     325606250916557431795983626356110631294008115727848805560023387167927233504,
                     39382357235489614581723060781553021112529911719440698176882885853963445705823):
                return 0
            try:
                Ed25519PublicKey.from_public_bytes(key).verify(signature, message)
                return 1
            except Exception: return 0
        def sha(ctx, message, n, out):
            del ctx
            C.memmove(out, hashlib.sha256(C.string_at(message, n)).digest(), 32)
            return 1
        cls.verify_cb, cls.sha_cb = VERIFY(verify), SHA256(sha)
        cls.crypto = Crypto(cls.verify_cb, cls.sha_cb, None)

    def trust(self, now=1760900000, version=38, trusted=1):
        return Trust((U8 * 32).from_buffer_copy(self.master_public), now, version, trusted)

    def headers(self, body):
        sig = b'ed25519=' + base64.b64encode(self.master_private.sign(body))
        key = self.fixture['master_key_id'].encode()
        return Headers(Text(sig, len(sig)), Text(key, len(key)))

    def entry(self, index=0, updated=1760900000):
        return dict(id='4c5f15237c866f6f', updated=updated,
                    listing=base64.b64encode(bytes.fromhex(self.hosts[index]['bytes'])).decode(),
                    players=5, max_players=16, reachable=True,
                    name='MASTER DISPLAY MUST NOT OVERRIDE HOST', map='wrongmap')

    def envelope(self, entries=None, time=1760900000):
        return dict(protocol=1, master=dict(key_id=self.fixture['master_key_id'], time=time),
                    servers=[self.entry()] if entries is None else entries)

    def read(self, obj, trust=None, headers=None, crypto=None):
        body = obj if isinstance(obj, bytes) else json.dumps(obj, separators=(',', ':')).encode()
        data = (U8 * len(body)).from_buffer_copy(body)
        out = Response()
        C.memset(C.byref(out), 0xa5, C.sizeof(out))
        ok = self.lib.directory_response_read(C.byref(out), data, len(body),
            C.byref(headers or self.headers(body)), C.byref(trust or self.trust()),
            C.byref(crypto or self.crypto))
        if not ok: self.assertEqual(bytes(out), bytes(C.sizeof(out)))
        return ok, out

    def test_fixed_signed_master_vector_and_populated_list(self):
        v = self.fixture['list']
        headers = Headers(Text(v['signature_header'].encode(), len(v['signature_header'])),
                          Text(v['signature_key_header'].encode(), len(v['signature_key_header'])))
        ok, out = self.read(v['body'].encode(), headers=headers)
        self.assertTrue(ok); self.assertEqual(out.count, 0)
        obj = self.envelope()
        body = json.dumps(obj, indent=2).encode()  # exact whitespace signed, never reserialized
        self.messages.clear()
        ok, out = self.read(body)
        self.assertTrue(ok); self.assertEqual(out.count, 1)
        self.assertEqual(self.messages[0], (self.master_public, body))
        self.assertEqual(out.entries[0].listing.name, b'OpenCE Dedicated')
        self.assertEqual(out.entries[0].listing.map, b'bloodgulch')
        self.assertEqual(out.entries[0].listing.players, 5)
        self.assertEqual(out.entries[0].reachable, 1)

    def test_raw_body_authentication_and_fail_closed_providers(self):
        body = json.dumps(self.envelope()).encode()
        headers = self.headers(body)
        for i in range(len(body)):
            changed = bytearray(body); changed[i] ^= 1
            self.assertFalse(self.read(bytes(changed), headers=headers)[0])
        self.assertFalse(self.read(body, trust=self.trust(trusted=0))[0])
        self.assertFalse(self.read(body, trust=self.trust(trusted=2))[0])
        self.assertFalse(self.read(body, crypto=Crypto(VERIFY(), self.sha_cb, None))[0])
        self.assertFalse(self.read(body, crypto=Crypto(self.verify_cb, SHA256(), None))[0])
        bad_sha = SHA256(lambda *args: 0)
        self.assertFalse(self.read(body, crypto=Crypto(self.verify_cb, bad_sha, None))[0])
        bad_verify = VERIFY(lambda *args: 2)
        self.assertFalse(self.read(body, crypto=Crypto(bad_verify, self.sha_cb, None))[0])
        changed_trust = self.trust(); changed_trust.key[0] ^= 1
        self.assertFalse(self.read(body, trust=changed_trust)[0])
        headers.signature_key = Text(b'0000000000000000', 16)
        self.assertFalse(self.read(body, headers=headers)[0])

    def test_master_clock_edges_and_entry_ttl(self):
        now = 1760900000
        for delta, expected in ((-301, 0), (-300, 1), (300, 1), (301, 0)):
            self.assertEqual(bool(self.read(self.envelope(time=now + delta))[0]), bool(expected))
        for delta, count in ((-90, 0), (-89, 1), (300, 1), (301, 0)):
            ok, out = self.read(self.envelope([self.entry(updated=now + delta)]))
            self.assertTrue(ok); self.assertEqual(out.count, count)
        for now in (0, 0xffffffff):
            obj = self.envelope([self.entry(updated=now)], time=now)
            self.assertTrue(self.read(obj, trust=self.trust(now=now))[0])
        self.assertFalse(self.read(self.envelope(time=0xffffffff), trust=self.trust(now=0))[0])

    def test_reject_malformed_envelopes_and_clear_partial_results(self):
        base = json.dumps(self.envelope(), separators=(',', ':')).encode()
        cases = [b'', b'null', b'[]', base + b'junk', base[:-1], b'\xef\xbb\xbf' + base,
                 base.replace(b'"protocol":1', b'"protocol":1,"pro\\u0074ocol":1'),
                 base.replace(b'"protocol":1', b'"protocol":01'),
                 base.replace(b'"protocol":1', b'"protocol":1.0'),
                 base.replace(b'"protocol":1', b'"protocol":1e0'),
                 base.replace(b'"time":1760900000', b'"time":1760900000,"time":1760900000'),
                 base.replace(b'1760900000', b'4294967296', 1),
                 base.replace(b'"protocol":1', b'"protocol":-1'),
                 b'{"ignored":"\xc0\xaf",' + base[1:],
                 b'{"ignored":"\\ud800",' + base[1:],
                 b'{"ignored":"\\udc00",' + base[1:],
                 b'{"ignored":' + b'[' * 13 + b'0' + b']' * 13 + b',' + base[1:]]
        for body in cases:
            with self.subTest(body=body[:90]): self.assertFalse(self.read(body)[0])
        # Servers parsed first, then envelope refusal: never leak partial rows.
        obj = self.envelope()
        ordered = dict(servers=obj['servers'], protocol=1, master=dict(key_id='0' * 16, time=1760900000))
        self.assertFalse(self.read(ordered)[0])
        for field in ('protocol', 'master', 'servers'):
            obj = self.envelope(); del obj[field]
            self.assertFalse(self.read(obj)[0])

    def test_unknown_fields_and_escaped_strings(self):
        obj = self.envelope()
        obj['future'] = {'x': [None, True, False, -1.2e30, {'\U0001f680': '\U0001f680'}]}
        body = json.dumps(obj, ensure_ascii=False).encode()
        self.assertTrue(self.read(body)[0])
        self.assertTrue(self.read(json.dumps(obj, ensure_ascii=True).encode())[0])
        body = body.replace(b'"listing"', b'"list\\u0069ng"')
        self.assertEqual(self.read(body)[1].count, 1)

    def test_skip_bad_entries_not_authenticated_valid_siblings(self):
        bad_entries = []
        for field, value in [('id', 'bad'), ('id', 'A' * 16), ('players', -1),
                             ('players', 256), ('max_players', '16'), ('updated', 1.5),
                             ('listing', '===='), ('listing', 'a' * 364)]:
            entry = self.entry(); entry[field] = value; bad_entries.append(entry)
        for index in (2, 3): bad_entries.append(self.entry(index))  # closed, bad signature
        for bad in bad_entries:
            ok, out = self.read(self.envelope([bad, self.entry()]))
            self.assertTrue(ok); self.assertEqual(out.count, 1)
        ok, out = self.read(self.envelope(), trust=self.trust(version=40))
        self.assertTrue(ok); self.assertEqual(out.count, 0)
        body = json.dumps(self.envelope(), separators=(',', ':')).encode()
        body = body.replace(b'"players":5', b'"players":5,"players":5')
        ok, out = self.read(body)
        self.assertTrue(ok); self.assertEqual(out.count, 0)  # entry-only refusal
        entry = self.entry(); entry['listing'] = entry['listing'][:-3] + 'x=='  # nonzero pad bits
        ok, out = self.read(self.envelope([entry]))
        self.assertTrue(ok); self.assertEqual(out.count, 0)

    def test_bounds_and_host_key_deduplication(self):
        newer = self.entry(updated=1760900001); newer['id'] = '0123456789abcdef'; newer['reachable'] = False
        ok, out = self.read(self.envelope([self.entry(), newer, self.entry()]))
        self.assertTrue(ok); self.assertEqual(out.count, 1)
        self.assertEqual(out.entries[0].id, b'0123456789abcdef')
        self.assertEqual(out.entries[0].reachable, 0)
        self.assertTrue(self.read(self.envelope([self.entry()] * 16))[0])
        self.assertFalse(self.read(self.envelope([self.entry()] * 17))[0])
        body = json.dumps(self.envelope()).encode()
        self.assertTrue(self.read(body + b' ' * (16384 - len(body)))[0])
        self.assertFalse(self.read(body + b' ' * (16385 - len(body)))[0])

    def test_sixteen_distinct_hosts_fill_typed_entries(self):
        from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
        from cryptography.hazmat.primitives.serialization import Encoding, PublicFormat
        entries = []
        for i in range(16):
            key = Ed25519PrivateKey.from_private_bytes(hashlib.sha256(f'public fixture {i}'.encode()).digest())
            raw = bytearray(bytes.fromhex(self.hosts[0]['bytes'])[:-64])
            raw[14:46] = key.public_key().public_bytes(Encoding.Raw, PublicFormat.Raw)
            item = self.entry(); item['id'] = f'{i:016x}'
            item['listing'] = base64.b64encode(raw + key.sign(b'hceu-lobby-1' + raw)).decode()
            entries.append(item)
        ok, out = self.read(self.envelope(entries))
        self.assertTrue(ok); self.assertEqual(out.count, 16)
        self.assertEqual(out.entries[15].id, b'000000000000000f')

    def test_sanitizer_response_bounds(self):
        cc = shutil.which(os.environ.get('CC', 'cc'))
        host_cc.skip_unless_sanitizer(self, ['-fsanitize=address,undefined'], cc)
        with tempfile.TemporaryDirectory(prefix='response-bounds-') as tmp:
            tmp = Path(tmp)
            obj = self.envelope(); obj['master']['key_id'] = '0' * 16
            fixture = tmp / 'response.json'; fixture.write_text(json.dumps(obj, separators=(',', ':')))
            exe = tmp / 'bounds'
            subprocess.run([host_cc.cc_for(['-fsanitize'], cc), '-std=c11', '-Os', '-Wall', '-Wextra', '-Werror',
                            '-fsanitize=address,undefined', '-I', str(ROOT / 'src'),
                            str(ROOT / 'tests/directory_response_bounds_test.c'), *self.sources,
                            '-o', str(exe)], check=True, timeout=60)
            result = subprocess.run([str(exe), str(fixture)], text=True, capture_output=True, timeout=30)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn('response bounds passed', result.stdout)

    def test_request_authenticated_finish_cancel_refresh_and_timeout(self):
        body = json.dumps(self.envelope()).encode()
        request = Request()
        generation = self.lib.directory_request_begin(C.byref(request), 3, 1)
        for offset in range(0, len(body), 17):
            chunk = body[offset:offset + 17]
            self.assertTrue(self.lib.directory_request_append(C.byref(request), generation, chunk, len(chunk)))
        headers, trust = self.headers(body), self.trust()
        self.assertTrue(self.lib.directory_request_finish(C.byref(request), generation,
                       C.byref(headers), C.byref(trust), C.byref(self.crypto)))
        self.assertEqual(request.status, 2)
        self.assertEqual(request.result.count, 1)
        self.assertEqual(bytes(request.response), bytes(16384))
        self.lib.directory_request_cancel(C.byref(request))
        self.assertEqual(bytes(request.result), bytes(C.sizeof(Response)))
        generation = self.lib.directory_request_begin(C.byref(request), 3, 1)
        self.lib.directory_request_append(C.byref(request), generation, body, len(body))
        newer = self.lib.directory_request_begin(C.byref(request), 4, 1)
        self.messages.clear()
        self.assertFalse(self.lib.directory_request_finish(C.byref(request), generation,
                        C.byref(headers), C.byref(trust), C.byref(self.crypto)))
        self.assertFalse(self.messages)
        self.lib.directory_request_append(C.byref(request), newer, body, len(body))
        self.lib.directory_request_tick(C.byref(request), 10004)
        self.assertFalse(self.lib.directory_request_finish(C.byref(request), newer,
                        C.byref(headers), C.byref(trust), C.byref(self.crypto)))
        self.assertFalse(self.messages)
        self.assertLess(C.sizeof(Request), 20 * 1024)

    def test_native_full_length_map_survives_typed_path(self):
        from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
        key = Ed25519PrivateKey.from_private_bytes(bytes.fromhex(
            'c5aa8df43f9f837bedb7442f31dcb7b166d38535076f094b85ce3a2e0b4458f7'))
        raw = bytes.fromhex(self.hosts[0]['bytes'])[:-64]
        offset = 65 + 1 + raw[65]
        old_length = raw[offset]
        raw = raw[:offset] + bytes([32]) + b'm' * 32 + raw[offset + 1 + old_length:]
        entry = self.entry(); entry['listing'] = base64.b64encode(raw + key.sign(b'hceu-lobby-1' + raw)).decode()
        ok, out = self.read(self.envelope([entry]))
        self.assertTrue(ok); self.assertEqual(out.entries[0].listing.map, b'm' * 32)
        self.assertEqual(C.sizeof(dict(Listing._fields_)['map']), 33)

    def test_pinned_native_reference_verifier(self):
        reference = os.environ.get('DIRECTORY_REFERENCE_VERIFIER')
        node = os.environ.get('NODE', shutil.which('node'))
        if not reference or not node: self.skipTest('set pinned OpenCE JS verifier and NODE for oracle')
        cases = [self.envelope(), self.envelope([self.entry(1)]), self.envelope([self.entry(3)]),
                 self.envelope([self.entry(updated=1760899910)]), self.envelope(time=1760899699)]
        payload = []
        for obj in cases:
            body = json.dumps(obj, separators=(',', ':')).encode()
            h = self.headers(body)
            payload.append(dict(body=base64.b64encode(body).decode(), signature=h.signature.data.decode(),
                                signatureKey=h.signature_key.data.decode()))
        script = r'''
const fs=require('fs'),crypto=require('crypto');
const input=JSON.parse(fs.readFileSync(0,'utf8'));
const code=fs.readFileSync(input.reference);
if(crypto.createHash('sha256').update(code).digest('hex')!=='68faf3849294b53eaf29369be2a3a1fb6e17fb0721480a0d739e383b6a0fd7f7')throw Error('unpinned reference');
const native=require(input.reference), subtle=crypto.webcrypto.subtle;
const master=native.parseMasters({masters:[{url:'https://fixture.invalid',key:input.key}]})[0];
(async()=>{const results=[];for(const c of input.cases){
const checked=await native.verifyList(subtle,master,Buffer.from(c.body,'base64'),new Headers({'Signature':c.signature,'Signature-Key':c.signatureKey}),1760900000);
const rows=[];if(checked.ok)for(const raw of checked.json.servers){const entry=native.readEntry(raw);if(!entry||entry.updated>1760900300||1760900000-entry.updated>=90)continue;
const parsed=await native.decodeListing(subtle,entry.listing);if(parsed&&parsed.network_version===38&&parsed.max_players>0&&parsed.players<=parsed.max_players)rows.push(parsed.name);}
results.push({ok:checked.ok,names:rows});}process.stdout.write(JSON.stringify(results));})().catch(e=>{console.error(e);process.exit(1)});
'''
        result = subprocess.run([node, '-e', script], input=json.dumps(dict(reference=reference,
                                key=self.fixture['master_public_key'], cases=payload)),
                                capture_output=True, text=True, timeout=30)
        self.assertEqual(result.returncode, 0, result.stderr)
        for obj, native in zip(cases, json.loads(result.stdout)):
            ok, out = self.read(obj)
            self.assertEqual(bool(ok), native['ok'])
            self.assertEqual([out.entries[i].listing.name.decode() for i in range(out.count)], native['names'])

if __name__ == '__main__': unittest.main()
