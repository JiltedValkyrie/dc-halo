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
                subprocess.run([host_cc.cc_for(flags, cc), '-std=c11', '-fasm', '-O1', '-g', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter', '-ffunction-sections', '-fdata-sections', '-Wl,--gc-sections', *flags, '-DDIRECTORY_CONSOLE_SETUP=1',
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

    def test_modem_profile_builds_with_console_setup(self):
        """v42 owner report 11-09: online setup was not persistent. The modem disc was built with the flag off, so it could not create or renew
        the console setup and refused one made elsewhere. The modem profile now turns it on; other builds keep it off; a command line value wins."""
        make = shutil.which('make')
        if not make: self.skipTest('no make')
        with tempfile.TemporaryDirectory() as tmp:
            stub = Path(tmp)/'t.mk'
            stub.write_text('\n'.join(('MP_FLAGS=', 'MP_ONLY_OBJS=', 'include mk/directory.mk', 'x:', '\t@echo [$(DIRECTORY_CONSOLE_SETUP)] $(MP_FLAGS)', '')))
            def run(*extra):
                return subprocess.run([make, '-f', str(stub), 'x', *extra], cwd=ROOT, capture_output=True, text=True).stdout
            self.assertTrue(run().startswith('[0]'))
            self.assertTrue(run('MP_XP_MODEM_PROFILE=0').startswith('[0]'))
            on = run('MP_XP_MODEM_PROFILE=1')
            self.assertTrue(on.startswith('[1]') and '-DDIRECTORY_CONSOLE_SETUP=1' in on)
            self.assertTrue(run('MP_XP_MODEM_PROFILE=1', 'DIRECTORY_CONSOLE_SETUP=0').startswith('[0]'))

    def test_online_setup_page_through_the_real_menu(self):
        """The hub row, the page, its action and B (tests/online_setup_page_test.c, real menu.c, the network side stubbed)."""
        cc = shutil.which(os.environ.get('CC', 'gcc'))
        sh4zam = Path(os.environ.get('SH4ZAM', ROOT/'third_party/SH4DER-PVR/third_party/sh4zam'))/'include'
        if not cc or not sh4zam.is_dir(): self.skipTest('needs a host compiler and SH4ZAM')
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp)/'t.exe'
            subprocess.run([cc, '-std=c11', '-fasm', '-O2', '-DDCE_MULTIPLAYER=1', '-DDIRECTORY_CONSOLE_SETUP=1', '-Wundef', '-Wall', '-Wextra', '-Werror', '-I', str(ROOT/'src'), '-I', str(sh4zam),
                            str(ROOT/'tests/online_setup_page_test.c'), str(ROOT/'src/menu.c'), str(ROOT/'src/lang.c'), str(ROOT/'src/controls.c'), str(ROOT/'src/map.c'), '-lm', '-o', str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn('online_setup_page: 0 failures', run.stdout)

    def test_online_setup_look(self):
        """Gouache 2026-11-10 (tests/online_setup_look_test.c, the real menu_draw.c through a recording sink): one title at one size with the dot alone,
        no bar on a status row, the row names what A does (TRY AGAIN, CHECK VMU only on a VMU fault), A SELECT and the version in the footer,
        the dial and the lost link in the note, the hub row's value never blank, LEAVE's two hints."""
        cc = shutil.which(os.environ.get('CC', 'gcc'))
        sh4zam = Path(os.environ.get('SH4ZAM', ROOT/'third_party/SH4DER-PVR/third_party/sh4zam'))/'include'
        if not cc or not sh4zam.is_dir(): self.skipTest('needs a host compiler and SH4ZAM')
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp)/'t.exe'
            subprocess.run([cc, '-std=c11', '-fasm', '-O2', '-DDCE_MULTIPLAYER=1', '-DDIRECTORY_CONSOLE_SETUP=1', '-Wundef', '-Wall', '-Wextra', '-Werror', '-I', str(ROOT/'src'), '-I', str(sh4zam),
                            str(ROOT/'tests/online_setup_look_test.c'), *(str(ROOT/'src'/n) for n in ('menu_draw.c', 'menu.c', 'lang.c', 'menu_widgets.c', 'font.c', 'controls.c', 'map.c')), '-lm', '-o', str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn('online_setup_look: 0 failures', run.stdout)
        text = (ROOT/'src/net/directory_console_text.h').read_text()
        for line in ('Dialling. About 30 seconds.', 'The connection dropped. Try again.'):
            self.assertIn('"'+line+'"', text)

    def test_disconnect_is_bounded_and_says_so(self):
        """The wait is one constant; the dial is aborted at once; the page says Hanging up; the route drain has a deadline (tests/mp_net_menu_test.c and opence_lobby_map_test.c run the behaviour)."""
        wait = (ROOT/'src/net/net_wait.h').read_text()
        self.assertIn('#define NET_CLOSE_WAIT_MS 8000u', wait)
        kos = (ROOT/'src/net/net_kos.c').read_text()
        self.assertIn('if (st == NET_L_STARTING && net.close_pending) net_abort_bringup();', kos)
        self.assertIn('modemDropLine()', kos)
        self.assertIn('_ppp_enter_phase(PPP_PHASE_DEAD)', kos)
        draw = (ROOT/'src/menu_draw.c').read_text()
        self.assertIn('Hanging up. Please wait.', draw)
        self.assertNotIn('a few seconds', draw.split('static void page_mp_leave')[1].split('static const mw_hint_t hints_check_vmu')[0])   # networking C9: no vague duration in the close note
        self.assertIn('Online play is not set up on this console.', draw)
        lobby = (ROOT/'src/net/opence_lobby.c').read_text()
        self.assertIn('net_wait_expired(close_started_ms, net_link_ms(), NET_CLOSE_WAIT_MS)', lobby)
        self.assertIn('xp_route_drained()', (ROOT/'src/net/xp_route_kos.c').read_text().split('int xp_route_start')[1].split('int xp_route_state')[0])

    def test_off_by_default_and_wording_in_one_place(self):
        mk = (ROOT/'mk/directory.mk').read_text()
        self.assertIn('DIRECTORY_CONSOLE_SETUP ?= $(if $(filter 1,$(MP_XP_MODEM_PROFILE)),1,0)', mk)
        draw = (ROOT/'src/menu_draw.c').read_text()
        self.assertIn('Online-play setup cannot be created in this build.', draw)
        self.assertIn('DCON_TEXT_OFFER', draw)
        text = (ROOT/'src/net/directory_console_text.h').read_text()
        for line in ('Saves online setup to this VMU. Connects to the internet.', 'Connecting...',
                     'Saving to VMU. Do not remove it.', 'Setup did not finish. Try again.'):
            self.assertIn('"'+line+'"', text)
        self.assertNotIn('DCON_TEXT_WORKING', text)
        self.assertNotIn('DCON_TEXT_GATHER', draw + text)   # #271: no wiggle screen, no percent

    def test_silent_key_takes_the_tls_timing_and_server_bytes(self):
        """#271 (Parity): the key salt holds the timing of every socket step and the server's bytes of the first TLS request; no gate, no screen."""
        fetch = (ROOT/'src/net/directory_fetch.c').read_text()
        self.assertIn('FETCH_TAP(NULL,0);', fetch)
        self.assertIn('FETCH_TAP(p,r>0?(size_t)r:0);', fetch)
        self.assertIn('directory_fetch_tap=console_tap;', kos := (ROOT/'src/net/directory_console_kos.c').read_text())
        self.assertIn('directory_fetch_tap=NULL;', kos)
        self.assertIn('mbedtls_sha256_update(&h,jitter,sizeof jitter)', kos)
        self.assertNotIn('DSET_GATHER', kos + (ROOT/'src/menu_draw.c').read_text() + (ROOT/'src/net/directory_setup.h').read_text())

    def test_renew_is_not_a_dead_end(self):
        """Owner 11-09: a card due renewal (a browser record whose enrollment failed, or a lapsed window) showed only CHECK VMU on ONLINE SETUP and
        FIND MATCH > JOIN, which read the same record again. With console setup on, A says RENEW NOW and runs the signed-time sync (no gather, same key);
        with it off nothing can renew here, so the hint stays CHECK VMU. The behaviour runs in tests/mp_net_menu_test.c (test_mp_engine, flag on)."""
        draw = (ROOT/'src/menu_draw.c').read_text()
        on, off = draw.split('#define ONLINE_HINTS', 2)[1:3]
        self.assertIn('DSET_RENEW?hints_setup_renew', on.splitlines()[0])
        self.assertEqual(off.splitlines()[0].strip(), 'hints_check_vmu')
        page = draw.split('static void page_mp_setup(')[1].split('\n}\n')[0]
        self.assertIn('else if (v->state == DSET_RENEW) row.label = "RENEW NOW";', page)   # the footer says A SELECT there (Gouache 11-10): the row names the action
        self.assertIn('case DSET_RENEW:c->note="Online-play setup needs to be renewed.";break;', draw)
        self.assertIn('case DSET_CLOCK:c->note="Set the console clock, then check again.";break;', draw)
        net = (ROOT/'src/net/menu_net.c').read_text()
        begin = net.split('static int online_begin(')[1].split('\n}\n')[0]
        guarded = begin.split('#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP')[1].split('#endif')[0]
        self.assertIn('if(v->state==DSET_RENEW){directory_platform_disarm();return directory_console_begin(0,action==2)?1:-1;}', guarded)
        # RENEW is only reached with an intact seed (a damaged one is NEEDS_TRANSFER first), so the sync, not a fresh gather, is the way out.
        runtime = (ROOT/'src/net/directory_runtime.c').read_text()
        self.assertLess(runtime.index('else if(!i&&!directory_seed_intact(package.data))out->state=DSET_NEEDS_TRANSFER;'), runtime.index('?DSET_RENEW:DSET_CLOCK;'))


if __name__ == '__main__':
    unittest.main()
