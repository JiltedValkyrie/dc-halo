"""Readiness worker lifecycle. Platform tests never create private real keys."""
from pathlib import Path
import shutil
import os
import subprocess
import tempfile
import unittest
from tests import host_cc
ROOT=Path(__file__).resolve().parents[1]
class DirectorySetup(unittest.TestCase):
    def test_actual_record_validation(self):
        cc=shutil.which('cc');deps=Path(os.environ.get('DIRECTORY_DEPS',ROOT/'build/directory-deps'))
        if not cc or not (deps/'native/monocypher.c').exists():self.skipTest('requires prepared pinned directory dependencies')
        host_cc.skip_unless_gc_sections(self,cc)   # the whole runtime file is linked; --gc-sections must drop what this harness does not use
        sources=[ROOT/'src/net/directory_runtime.c',ROOT/'src/net/directory_seed.c',ROOT/'tests/directory_platform_test.c']
        sources += [deps/'native'/name for name in ('monocypher.c','monocypher-ed25519.c')]
        sources += [deps/'mbedtls/library'/name for name in ('sha256.c','platform_util.c','platform.c')]
        with tempfile.TemporaryDirectory() as temp:
            for name,flags in host_cc.runnable(self,[('strict',[]),('sanitize',['-fsanitize=address,undefined','-fno-omit-frame-pointer'])],cc):
                exe=Path(temp)/name
                subprocess.run([host_cc.cc_for(flags, host_cc.gc_sections_cc(cc) or cc, posix=host_cc.gc_sections_cc(cc)==host_cc.posix_cc(cc)),'-std=c11','-O1','-g','-Wall','-Wextra','-Werror','-ffunction-sections','-fdata-sections',*flags,
                    '-DMBEDTLS_CONFIG_FILE="directory_tls_profile.h"','-I'+str(ROOT/'src'),'-I'+str(ROOT/'src/net'),
                    '-I'+str(deps/'mbedtls/include'),'-I'+str(deps/'mbedtls/library'),'-I'+str(deps/'native'),
                    '-I'+str(ROOT/'tests/fixtures/directory_kos'),*map(str,sources),'-Wl,--gc-sections','-o',str(exe)],check=True)
                result=host_cc.run([str(exe)],capture_output=True,text=True)
                self.assertEqual(result.returncode,0,result.stdout+result.stderr)
                self.assertIn('checks PASS',result.stdout)

    def test_worker_lifetime(self):
        cc=shutil.which('cc')
        if not cc:self.skipTest('requires host C compiler')
        with tempfile.TemporaryDirectory() as temp:
            for name,flags in host_cc.runnable(self,[('strict',[]),('sanitize',['-fsanitize=address,undefined','-fno-omit-frame-pointer'])],cc):
                exe=Path(temp)/name
                subprocess.run([host_cc.cc_for(flags, cc),'-std=c11','-O1','-g','-Wall','-Wextra','-Werror',*flags,
                    '-I'+str(ROOT/'src'),'-I'+str(ROOT/'tests/fixtures/directory_kos'),
                    str(ROOT/'src/net/directory_setup.c'),str(ROOT/'tests/directory_setup_test.c'),'-o',str(exe)],check=True)
                result=subprocess.run([str(exe)],capture_output=True,text=True)
                self.assertEqual(result.returncode,0,result.stdout+result.stderr)
                self.assertIn('checks PASS',result.stdout)
if __name__=='__main__':unittest.main()
