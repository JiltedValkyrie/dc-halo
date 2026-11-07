"""Compile the actual native codec + lifecycle under strict/fast/sanitizer builds."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile
import unittest

ROOT=Path(__file__).resolve().parents[1]

class FlowTests(unittest.TestCase):
    def compile_run(self, cc, options):
        if not shutil.which(cc):self.skipTest(f'{cc} unavailable')
        with tempfile.TemporaryDirectory() as td:
            target=Path(td)/'flow_test'
            subprocess.run([cc,'-std=c11','-Wall','-Wextra','-Werror',*options,
                '-I',str(ROOT/'src/net'),str(ROOT/'src/net/copyleft/opence_session.c'),
                str(ROOT/'src/net/copyleft/chupathingy_flow.c'),str(ROOT/'tests/chupathingy_flow_test.c'),
                '-o',str(target)],check=True,capture_output=True,text=True,timeout=60)
            env={**os.environ,'ASAN_OPTIONS':'detect_leaks=1:halt_on_error=1','UBSAN_OPTIONS':'halt_on_error=1'}
            result=subprocess.run([str(target)],capture_output=True,text=True,check=True,timeout=20,env=env)
            self.assertIn('synthetic lifecycle only',result.stdout)
            self.assertIn('PASS ',result.stdout)

    def test_gcc_strict(self):self.compile_run('gcc',['-O2'])
    def test_gcc_fast_math(self):self.compile_run('gcc',['-O2','-ffast-math'])
    def test_clang_strict(self):self.compile_run('clang',['-O2'])
    def test_address_undefined_sanitizers(self):
        self.compile_run('clang',['-O1','-g','-fno-omit-frame-pointer','-fsanitize=address,undefined'])

if __name__=='__main__':unittest.main()
