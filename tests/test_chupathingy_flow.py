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
                '-I',str(ROOT/'src/net'),str(ROOT/'src/net/opence_session.c'),
                str(ROOT/'src/net/chupathingy_flow.c'),str(ROOT/'tests/chupathingy_flow_test.c'),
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

class BuildGateTests(unittest.TestCase):
    def run_make(self,*args):
        if not shutil.which('make'):self.skipTest('make unavailable')
        with tempfile.TemporaryDirectory() as td:
            makefile=Path(td)/'Makefile'
            makefile.write_text('MP_FLAGS = -DDCE_MULTIPLAYER=1\nMP_ONLY_OBJS = base.o\nMP_OBJS = game.o\n'
                'all:\n\t@echo FLAGS=$(MP_FLAGS) OBJECTS=$(MP_ONLY_OBJS)\n'
                'include '+str(ROOT/'mk/chupathingy.mk')+'\n.PHONY: FORCE\nFORCE:\n')
            return subprocess.run(['make','--no-print-directory','-f',str(makefile),'all',*args],
                capture_output=True,text=True,timeout=10,cwd=td)

    def test_default_off(self):
        r=self.run_make();self.assertEqual(r.returncode,0,r.stderr)
        self.assertNotIn('DCE_CHUPATHINGY',r.stdout);self.assertNotIn('chupathingy_flow',r.stdout)
    def test_on_requires_native(self):
        r=self.run_make('MP_CHUPATHINGY=1');self.assertNotEqual(r.returncode,0)
        self.assertIn('requires MP_OPENCE=1',r.stderr)
    def test_on_links_only_when_explicit(self):
        r=self.run_make('MP_CHUPATHINGY=1','MP_OPENCE=1');self.assertEqual(r.returncode,0,r.stderr)
        self.assertIn('-DDCE_CHUPATHINGY=1',r.stdout);self.assertIn('chupathingy_flow.o',r.stdout)
    def test_invalid_gate_values(self):
        for value in ('yes','2','0 1',''):
            with self.subTest(value=value):self.assertNotEqual(self.run_make('MP_CHUPATHINGY='+value).returncode,0)

if __name__=='__main__':unittest.main()
