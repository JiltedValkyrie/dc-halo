"""Console setup logic under strict + sanitizers, with an independent Python check of what it writes and signs. Throwaway bytes only."""
import base64
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from tests import host_cc
ROOT = Path(__file__).resolve().parents[1]
MASTER = bytes([1, 2, 3, 4, 5, 6, 7, 8])+bytes(24)


class DirectoryConsole(unittest.TestCase):
    def test_logic(self):
        cc = shutil.which('cc')
        deps = Path(os.environ.get('DIRECTORY_DEPS', ROOT/'build/directory-deps'))
        if not cc or not (deps/'native/monocypher.c').exists():
            self.skipTest('requires prepared pinned directory dependencies')
        try:
            from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey, Ed25519PublicKey
            from cryptography.hazmat.primitives.serialization import Encoding, PublicFormat
        except ImportError:
            self.skipTest('requires cryptography')
        n = ROOT/'src/net'
        sources = [n/'directory_console.c', n/'directory_seed.c', n/'directory_sign.c', n/'directory_response.c', n/'directory_listing.c', n/'directory_crypto.c', ROOT/'tests/directory_console_test.c']
        sources += [deps/'native'/x for x in ('directory_native_crypto.c', 'monocypher.c', 'monocypher-ed25519.c')]
        sources += [deps/'mbedtls/library'/x for x in ('sha256.c', 'sha512.c', 'hkdf.c', 'md.c', 'platform_util.c', 'platform.c')]
        master_id = hashlib.sha256(MASTER).hexdigest()[:16]
        with tempfile.TemporaryDirectory() as temp:
            temp = Path(temp)
            # The key is only known after a run, so the challenge is formed in two passes.
            for name, flags in host_cc.runnable(self,[('strict', []), ('sanitize', ['-fsanitize=address,undefined', '-fno-omit-frame-pointer'])],cc):
                exe = temp/name
                subprocess.run([host_cc.cc_for(flags, cc), '-std=c11', '-O1', '-g', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter', '-ffunction-sections', '-fdata-sections', '-Wl,--gc-sections', *flags, '-DDIRECTORY_CONSOLE_SETUP=1',
                                '-DMBEDTLS_CONFIG_FILE="directory_tls_profile.h"', '-I'+str(ROOT/'src'), '-I'+str(n),
                                '-I'+str(deps/'mbedtls/include'), '-I'+str(deps/'mbedtls/library'), '-I'+str(deps/'native'),
                                *map(str, sources), '-o', str(exe)], check=True)
                # Setup derives from fixed test bytes: same key each run, so ask a first run with a placeholder for it.
                key = self.key_of(exe, temp, master_id)
                public = key[40:72]
                challenge = {'protocol': 1, 'masterKeyId': master_id, 'keyId': hashlib.sha256(public).hexdigest()[:16],
                             'publicKey': 'ed25519:'+public.hex(), 'challenge': 'a'*32, 'expires': 1793800060, 'serverTime': 1793800000, 'sessionBinding': 'b'*64}
                (temp/'challenge.json').write_text(json.dumps(challenge))  # json.dumps spacing, as public_enroll.py sends
                result = subprocess.run([str(exe), str(temp), str(temp/'challenge.json')], capture_output=True, text=True)
                self.assertEqual(result.returncode, 0, result.stdout+result.stderr)
                self.assertIn('checks PASS', result.stdout)
                key = (temp/'HALONETK').read_bytes()
                self.assertEqual(key[:8], b'DCESIGN1')
                self.assertEqual(hashlib.sha256(key[:72]).digest(), key[72:])
                derived = Ed25519PrivateKey.from_private_bytes(key[8:40]).public_key().public_bytes(Encoding.Raw, PublicFormat.Raw)
                self.assertEqual(derived, key[40:72])
                seed = (temp/'HALONETR').read_bytes()
                self.assertEqual(seed[:8], b'DCERN001')
                self.assertEqual(hashlib.sha256(seed[:64]).digest(), seed[64:])
                self.assertEqual(int.from_bytes(seed[44:48], 'little'), 2)
                sent = json.loads((temp/'register.json').read_text())
                self.assertEqual(set(sent), {'publicKey', 'challenge', 'signature'})
                self.assertEqual(len(sent['signature']), 88)
                proof = '\n'.join(('DCE-Device-Enrollment-v1', master_id, sent['publicKey'], 'a'*32, '1793800060', 'b'*64)).encode()
                Ed25519PublicKey.from_public_bytes(derived).verify(base64.b64decode(sent['signature']), proof)
                self.assertNotIn(key[8:40].hex(), json.dumps(sent))

    def key_of(self, exe, temp, master_id):
        """Same fixed test root gives the same key; the first pass stops at the first enroll assert, after dumping it."""
        (temp/'challenge.json').write_text('{}')
        subprocess.run([str(exe), str(temp), str(temp/'challenge.json')], capture_output=True)
        return (temp/'HALONETK').read_bytes()

    def test_off_by_default_and_wording_in_one_place(self):
        mk = (ROOT/'mk/directory.mk').read_text()
        self.assertIn('DIRECTORY_CONSOLE_SETUP ?= 0', mk)
        draw = (ROOT/'src/menu_draw.c').read_text()
        self.assertIn('Online-play setup cannot be created in this build.', draw)
        self.assertIn('DCON_TEXT_OFFER', draw)
        text = (ROOT/'src/net/directory_console_text.h').read_text()
        for line in ('Saves online setup to this VMU. Connects to the internet.', 'Keep moving the stick and both triggers.', 'Connecting...',
                     'Saving to VMU. Do not remove it.', 'Could not finish online setup. Try again.'):
            self.assertIn('"'+line+'"', text)
        self.assertNotIn('DCON_TEXT_WORKING', text)
        self.assertIn('DCON_TEXT_GATHER " %u%%"', draw)


if __name__ == '__main__':
    unittest.main()
