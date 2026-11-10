"""Actual native TLS/parser/VMU-ratchet primitives; no device or paired network.

Pinned dependencies are prepared from OPENCE_SOURCE into the test's own output.
Live HTTPS is an explicit separate harness invocation, never part of unit tests.
"""
import concurrent.futures
import os
from tests.opence_path import config_value
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from tests.opence_path import pinned_opence
from tools.net.prepare_directory_tls import prepare as tls_prepare
from tools.net.prepare_directory_crypto import prepare as crypto_prepare
from tools.net.provision_directory_seed import package
from tools.net.configure_directory import encode
import binascii
import hashlib
import struct
import zlib
from tests import host_cc

ROOT=Path(__file__).resolve().parents[1]

class DirectoryRuntime(unittest.TestCase):
    def test_public_dce_config_and_private_host_identity_layout(self):
        from tools.net.provision_directory_identity import package as identity_package
        from tools.net.configure_directory import network_version
        public=encode('https://example.org','11'*32,b'\x30\x00','dce',45150)
        self.assertEqual(public[:8],b'DCEDIR02')
        self.assertEqual(struct.unpack_from('<H',public,8)[0],network_version('dce'))
        self.assertEqual(struct.unpack_from('<H',public,46)[0],45150)
        self.assertEqual(public[48:59],b'example.org')
        for port in (-1,1,1023,65536):
            with self.assertRaises(ValueError):encode('https://example.org','11'*32,b'\x30\x00','dce',port)
        data,key=identity_package(bytes(range(32))) # public TEST seed only
        self.assertEqual(len(data),232);self.assertEqual(len(key),32)
        self.assertEqual(struct.unpack_from('<I',data,72)[0],104)
        self.assertEqual(data[128:136],b'DCESIGN1')
        self.assertEqual(data[168:200],key)
        self.assertEqual(data[200:],hashlib.sha256(data[128:200]).digest())
        checked=bytearray(data);crc=struct.unpack_from('<H',checked,70)[0]
        checked[70:72]=b'\0\0';self.assertEqual(crc,binascii.crc_hqx(checked,0))

    def test_actual_publisher_lifetime(self):
        cc=shutil.which(os.environ.get('CC','cc'))
        if not cc:self.skipTest('requires host C compiler')
        with tempfile.TemporaryDirectory() as temp:
            for name,flags in host_cc.runnable(self,[('strict',[]),('sanitize',['-fsanitize=address,undefined','-fno-omit-frame-pointer'])],cc):
                exe=Path(temp)/name
                subprocess.run([host_cc.cc_for(flags, cc),'-std=c11','-O1','-g','-Wall','-Wextra','-Werror',*flags,
                    '-I'+str(ROOT/'tests/fixtures/directory_kos'),'-I'+str(ROOT/'src'),
                    str(ROOT/'tests/directory_publish_test.c'),str(ROOT/'src/net/directory_publish.c'),'-o',str(exe)],check=True,capture_output=True,timeout=60)
                result=subprocess.run([str(exe)],capture_output=True,text=True,timeout=30)
                self.assertEqual(result.returncode,0,result.stdout+result.stderr)
                self.assertIn('checks PASS',result.stdout)

    def test_actual_worker_lifetime(self):
        cc=shutil.which(os.environ.get('CC','cc'))
        if not cc:self.skipTest('requires host C compiler')
        with tempfile.TemporaryDirectory() as temp:
            out=Path(temp)
            (out/'test').mkdir()
            boot=bytes(i&255 for i in range(60*2048+17))
            build_crc=zlib.crc32(b'DCV1'+struct.pack('<I',len(boot)),zlib.crc32(boot))
            paths=('test/bsp/test.dcc','test/map.bin','test/mpgame.bin','test/tagindex.bin','test/weapons.bin')
            catalog_crc=zlib.crc32(b''.join(struct.pack('<128sII',p.encode(),1,0) for p in paths))
            for name,flags in host_cc.runnable(self,[('strict',[]),('sanitize',['-fsanitize=address,undefined','-fno-omit-frame-pointer']),('serial',['-DSERIAL_VERBOSE=1']),('serial-sanitize',['-DSERIAL_VERBOSE=1','-fsanitize=address,undefined','-fno-omit-frame-pointer'])],cc):
                (out/'DIRNATIVE.CFG').write_bytes(encode('https://example.org','00'*32,b'\x30\x00'))
                (out/'DIRDCE.CFG').write_bytes(encode('https://example.org','00'*32,b'\x30\x00','dce',45150))
                exe=out/name
                subprocess.run([host_cc.cc_for(flags, cc),'-std=c11','-O1','-g','-Wall','-Wextra','-Werror',*flags,
                    '-DDIRECTORY_CONFIG_ROOT="'+out.as_posix()+'"','-DDISCIO_REAL=1',
                    '-DTEST_BUILD_CRC='+str(build_crc)+'u','-DTEST_CATALOG_CRC='+str(catalog_crc)+'u',
                    '-I'+str(ROOT/'tests/fixtures/directory_kos'),
                    '-I'+str(ROOT/'src'),str(ROOT/'tests/directory_worker_test.c'),
                    str(ROOT/'src/net/directory_runtime.c'),
                    '-o',str(exe)],check=True,capture_output=True,timeout=60)
                result=subprocess.run([str(exe)],capture_output=True,text=True,timeout=30)
                self.assertEqual(result.returncode,0,result.stdout+result.stderr)
                self.assertIn('checks PASS',result.stdout)

    def test_private_vms_layout_and_explicit_clock_policy(self):
        seed=bytes(range(32)) # public TEST vector only
        data=package(seed,1000)
        self.assertEqual(len(data),224)
        self.assertEqual(struct.unpack_from('<I',data,72)[0],96)
        body=data[128:]
        self.assertEqual(body[:8],b'DCERN001')
        self.assertEqual(body[64:],hashlib.sha256(body[:64]).digest())
        self.assertEqual(struct.unpack_from('<I',body,44)[0],0)
        checked=bytearray(data);crc=struct.unpack_from('<H',checked,70)[0]
        checked[70:72]=b'\0\0';self.assertEqual(crc,binascii.crc_hqx(checked,0))
        enabled=package(seed,1000,True,1)
        self.assertEqual(struct.unpack_from('<I',enabled,128+44)[0],1)
        self.assertEqual(struct.unpack_from('<I',enabled,128+56)[0],87400)

    def test_actual_c_http_seed_faults(self):
        cc=shutil.which(os.environ.get('CC','cc'))
        source=pinned_opence()
        if not cc or not source:
            self.skipTest('requires a host compiler and pinned OPENCE_SOURCE')
        host_cc.skip_unless_posix(self,cc)   # sockets / poll: native, or the WSL gcc on Windows
        with tempfile.TemporaryDirectory() as temp:
            out=Path(temp);tls=out/'tls';native=out/'native'
            tls_prepare(source,tls);crypto_prepare(Path(source),native)
            flags=['-std=c11','-Os','-Wall','-Wextra','-Werror','-ffunction-sections','-fdata-sections',
                '-DMBEDTLS_CONFIG_FILE="directory_tls_profile.h"','-I'+str(ROOT/'src'),
                '-I'+str(ROOT/'src/net'),'-I'+str(tls/'include'),'-I'+str(tls/'library'),'-I'+str(native)]
            units=list((tls/'library').glob('*.c'))
            units += [native/n for n in ('directory_native_crypto.c','monocypher.c','monocypher-ed25519.c')]
            units += [ROOT/'src/net'/('directory_'+n+'.c') for n in ('seed','fetch','http','crypto','request','response','listing')]
            def compile(source):
                obj=out/(source.stem+'.o')
                built=subprocess.run([host_cc.cc_for(flags, cc, posix=True),*flags,'-c',str(source),'-o',str(obj)],capture_output=True,timeout=60)
                self.assertEqual(built.returncode,0,source.name+': '+host_cc.text_of(built))
                return obj
            with concurrent.futures.ThreadPoolExecutor(max_workers=2) as pool:
                objects=list(pool.map(compile,units))
            exe=out/'runtime-test'
            # ~130 objects with the absolute shard temp path overran the Windows command line (cmd.exe 8191, wsl.exe): link by short names from the object folder
            linked=subprocess.run([host_cc.cc_for(flags, cc, posix=True),*flags,str(ROOT/'tests/directory_runtime_test.c'),*(o.name for o in objects),
                '-Wl,--gc-sections','-o',exe.name],cwd=out,capture_output=True,timeout=120)
            self.assertEqual(linked.returncode,0,'link: '+host_cc.text_of(linked))
            result=host_cc.run([str(exe)],check=True,capture_output=True,text=True,timeout=30)
            self.assertIn('checks=286 PASS',result.stdout)

if __name__=='__main__':unittest.main()
